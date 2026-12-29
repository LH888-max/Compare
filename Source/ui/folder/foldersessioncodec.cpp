#include "foldersessioncodec.h"
#include "foldersessionstate.h"

#include "asynctaskhost.h"
#include "executablecomparer.h"
#include "folderalignoverridedialog.h"
#include "folderpatch.h"
#include "folderreport.h"
#include "folderresultmodel.h"
#include "foldersyncpanel.h"
#include "printbus.h"
#include "textrulepresets.h"
#include "toastwidget.h"
#include "workflowux.h"
#include "i18n.h"

#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>

#include <atomic>
#include <memory>

using namespace foldercommon;

FolderSessionCodec::FolderSessionCodec(QObject* parent)
    : QObject(parent),
      snapshotTaskHost_(new comparetask::AsyncTaskHost(this)),
      scanCache_(std::make_shared<foldercompare::FolderScanCache>())
{
}

FolderSessionCodec::~FolderSessionCodec()
{
    cancelAndWait();
}

void FolderSessionCodec::attachWidgets(const FolderSessionWidgets& widgets)
{
    ui_ = widgets;
}

bool FolderSessionCodec::isRunning() const
{
    return snapshotTaskHost_ && snapshotTaskHost_->isRunning();
}

void FolderSessionCodec::requestCancel()
{
    if (snapshotTaskHost_) snapshotTaskHost_->requestCancel();
}

void FolderSessionCodec::cancelAndWait()
{
    if (snapshotTaskHost_) snapshotTaskHost_->cancelAndWait();
}

void FolderSessionCodec::setAlignmentOverrides(
    const QVector<foldercompare::AlignmentOverrideRule>& rules)
{
    alignmentOverrides_ = rules;
    if (ui_.alignOverridesButton) {
        int enabledCount = 0;
        for (const auto& r : std::as_const(alignmentOverrides_)) {
            if (r.enabled && !r.leftPattern.trimmed().isEmpty() && !r.rightTemplate.trimmed().isEmpty()) {
                ++enabledCount;
            }
        }
        ui_.alignOverridesButton->setText(
            enabledCount > 0
                ? i18n::tr("对齐覆盖规则 (%1)...").arg(enabledCount)
                : i18n::tr("对齐覆盖规则..."));
    }
}

bool FolderSessionCodec::editAlignmentOverrides(bool isBusy)
{
    if (isBusy) return false;
    FolderAlignOverrideDialog dlg(alignmentOverrides_, ui_.hostWidget);
    if (dlg.exec() != QDialog::Accepted) return false;
    setAlignmentOverrides(dlg.rules());
    return true;
}

void FolderSessionCodec::setAdvancedFilter(const FolderAdvancedFilterConfig& config)
{
    advancedFilter_ = config;
    if (ui_.advancedFiltersButton) {
        const int active = advancedFilter_.activeRuleCount();
        ui_.advancedFiltersButton->setText(
            active > 0
                ? i18n::tr("高级过滤 (%1)...").arg(active)
                : i18n::tr("高级过滤..."));
    }
}

bool FolderSessionCodec::editAdvancedFilters(bool isBusy)
{
    if (isBusy) return false;
    FolderAdvancedFilterDialog dlg(advancedFilter_, ui_.hostWidget);
    if (dlg.exec() != QDialog::Accepted) return false;
    setAdvancedFilter(dlg.config());
    return true;
}

void FolderSessionCodec::invalidateScanCache()
{
    if (scanCache_) {
        scanCache_->invalidateAll();
    }
}

QJsonObject FolderSessionCodec::sessionState() const
{
    FolderSessionState s;
    s.leftPath = ui_.leftEdit ? ui_.leftEdit->text() : QString();
    s.rightPath = ui_.rightEdit ? ui_.rightEdit->text() : QString();
    s.includePatterns = ui_.includeEdit ? ui_.includeEdit->text() : QString();
    s.excludePatterns = ui_.excludeEdit ? ui_.excludeEdit->text() : QString();
    s.exactContent = ui_.exactCheck && ui_.exactCheck->isChecked();
    s.includeHidden = ui_.hiddenCheck && ui_.hiddenCheck->isChecked();
    s.compareEmptyDirs = ui_.emptyDirsCheck && ui_.emptyDirsCheck->isChecked();
    s.compareModifiedTime = ui_.modifiedTimeCheck && ui_.modifiedTimeCheck->isChecked();
    s.ignoreDstHour = ui_.ignoreDstCheck && ui_.ignoreDstCheck->isChecked();
    s.compareRules = ui_.rulesCompareCheck && ui_.rulesCompareCheck->isChecked();
    s.rulesIgnoreWs = ui_.rulesIgnoreWsCheck ? ui_.rulesIgnoreWsCheck->isChecked() : true;
    s.rulesIgnoreCase = ui_.rulesIgnoreCaseCheck && ui_.rulesIgnoreCaseCheck->isChecked();
    s.rulesIgnoreEol = ui_.rulesIgnoreEolCheck ? ui_.rulesIgnoreEolCheck->isChecked() : true;
    s.rulesIgnoreComments = ui_.rulesIgnoreCommentsCheck && ui_.rulesIgnoreCommentsCheck->isChecked();
    s.rulesStructured = ui_.rulesStructuredCheck ? ui_.rulesStructuredCheck->isChecked() : true;
    s.rulesIgnoreRegex = ui_.rulesIgnoreRegexEdit ? ui_.rulesIgnoreRegexEdit->text() : QString();
    s.expandArchives = ui_.expandArchivesCheck && ui_.expandArchivesCheck->isChecked();
    s.compareAttributes = ui_.compareAttributesCheck && ui_.compareAttributesCheck->isChecked();
    s.compareSymlinks = ui_.compareSymlinksCheck && ui_.compareSymlinksCheck->isChecked();
    s.compareFileVersions = ui_.compareFileVersionsCheck && ui_.compareFileVersionsCheck->isChecked();
    s.syncBackup = ui_.syncPanel && ui_.syncPanel->backupBeforeOverwrite();
    s.modifiedTimeTolerance = ui_.modifiedTimeToleranceSpin ? ui_.modifiedTimeToleranceSpin->value() : 2;
    s.quickFilter = ui_.quickFilterEdit ? ui_.quickFilterEdit->text() : QString();
    s.ignoreStructure = ui_.ignoreFolderStructureCheck && ui_.ignoreFolderStructureCheck->isChecked();
    if (ui_.syncPanel) s.syncOperation = ui_.syncPanel->syncOperationIndex();
    s.advancedFilter = advancedFilter_;
    s.alignmentOverrides = alignmentOverrides_;
    return s.toJson();
}

bool FolderSessionCodec::restoreState(const QJsonObject& state,
                                      bool isBusy,
                                      bool syncFocusedMode,
                                      QString* error)
{
    if (isBusy) {
        if (error) *error = i18n::tr("文件夹任务仍在运行，请等待结束后再恢复会话。");
        return false;
    }
    const FolderSessionState s = FolderSessionState::fromJson(state, syncFocusedMode);
    if (ui_.leftEdit) ui_.leftEdit->setText(s.leftPath);
    if (ui_.rightEdit) ui_.rightEdit->setText(s.rightPath);
    if (ui_.includeEdit) ui_.includeEdit->setText(s.includePatterns);
    if (ui_.excludeEdit) ui_.excludeEdit->setText(s.excludePatterns);
    if (ui_.exactCheck) ui_.exactCheck->setChecked(s.exactContent);
    if (ui_.hiddenCheck) ui_.hiddenCheck->setChecked(s.includeHidden);
    if (ui_.emptyDirsCheck) ui_.emptyDirsCheck->setChecked(s.compareEmptyDirs);
    if (ui_.modifiedTimeCheck) ui_.modifiedTimeCheck->setChecked(s.compareModifiedTime);
    if (ui_.ignoreDstCheck) ui_.ignoreDstCheck->setChecked(s.ignoreDstHour);
    if (ui_.rulesCompareCheck) ui_.rulesCompareCheck->setChecked(s.compareRules);
    if (ui_.rulesIgnoreWsCheck) ui_.rulesIgnoreWsCheck->setChecked(s.rulesIgnoreWs);
    if (ui_.rulesIgnoreCaseCheck) ui_.rulesIgnoreCaseCheck->setChecked(s.rulesIgnoreCase);
    if (ui_.rulesIgnoreEolCheck) ui_.rulesIgnoreEolCheck->setChecked(s.rulesIgnoreEol);
    if (ui_.rulesIgnoreCommentsCheck) ui_.rulesIgnoreCommentsCheck->setChecked(s.rulesIgnoreComments);
    if (ui_.rulesStructuredCheck) ui_.rulesStructuredCheck->setChecked(s.rulesStructured);
    if (ui_.rulesIgnoreRegexEdit) ui_.rulesIgnoreRegexEdit->setText(s.rulesIgnoreRegex);
    if (ui_.expandArchivesCheck) ui_.expandArchivesCheck->setChecked(s.expandArchives);
    if (ui_.compareAttributesCheck) ui_.compareAttributesCheck->setChecked(s.compareAttributes);
    if (ui_.compareSymlinksCheck) ui_.compareSymlinksCheck->setChecked(s.compareSymlinks);
    if (ui_.compareFileVersionsCheck) ui_.compareFileVersionsCheck->setChecked(s.compareFileVersions);
    if (ui_.syncPanel) ui_.syncPanel->setBackupBeforeOverwrite(s.syncBackup);
    if (ui_.modifiedTimeToleranceSpin) ui_.modifiedTimeToleranceSpin->setValue(s.modifiedTimeTolerance);
    if (ui_.quickFilterEdit) ui_.quickFilterEdit->setText(s.quickFilter);
    if (ui_.ignoreFolderStructureCheck) ui_.ignoreFolderStructureCheck->setChecked(s.ignoreStructure);
    if (ui_.syncPanel) ui_.syncPanel->setSyncOperationIndex(s.syncOperation);
    setAdvancedFilter(s.advancedFilter);
    setAlignmentOverrides(s.alignmentOverrides);
    return true;
}

foldercompare::FolderCompareOptions FolderSessionCodec::buildCurrentCompareOptions(bool bypassScanCache) const
{
    foldercompare::FolderCompareOptions options;
    options.compareContent = ui_.exactCheck && ui_.exactCheck->isChecked();
    options.includeHidden = ui_.hiddenCheck && ui_.hiddenCheck->isChecked();
    options.compareEmptyDirs = ui_.emptyDirsCheck && ui_.emptyDirsCheck->isChecked();
    options.compareModifiedTimes = ui_.modifiedTimeCheck && ui_.modifiedTimeCheck->isChecked();
    options.ignoreDstHour = ui_.ignoreDstCheck && ui_.ignoreDstCheck->isChecked();
    options.compareRules = ui_.rulesCompareCheck && ui_.rulesCompareCheck->isChecked();
    options.rulesIgnoreWhitespace = ui_.rulesIgnoreWsCheck && ui_.rulesIgnoreWsCheck->isChecked();
    options.rulesIgnoreCase = ui_.rulesIgnoreCaseCheck && ui_.rulesIgnoreCaseCheck->isChecked();
    options.rulesIgnoreEol = ui_.rulesIgnoreEolCheck && ui_.rulesIgnoreEolCheck->isChecked();
    options.rulesIgnoreComments = ui_.rulesIgnoreCommentsCheck && ui_.rulesIgnoreCommentsCheck->isChecked();
    options.rulesStructuredNormalize = ui_.rulesStructuredCheck && ui_.rulesStructuredCheck->isChecked();
    if (ui_.rulesIgnoreRegexEdit) {
        options.rulesIgnorePatterns = textcompare::splitIgnorePatternString(
            ui_.rulesIgnoreRegexEdit->text());
    }
    options.expandArchives = ui_.expandArchivesCheck && ui_.expandArchivesCheck->isChecked();
    options.compareAttributes = ui_.compareAttributesCheck && ui_.compareAttributesCheck->isChecked();
    options.compareSymlinks = ui_.compareSymlinksCheck && ui_.compareSymlinksCheck->isChecked();
    options.compareFileVersions = ui_.compareFileVersionsCheck && ui_.compareFileVersionsCheck->isChecked();
    if (options.compareFileVersions) {
        options.versionExtractor = executablecompare::readPeFileVersionFast;
    }
    options.minFileSizeBytes = advancedFilter_.minFileSizeBytes;
    options.maxFileSizeBytes = advancedFilter_.maxFileSizeBytes;
    options.minModifiedMs = advancedFilter_.minModifiedMs;
    options.maxModifiedMs = advancedFilter_.maxModifiedMs;
    options.attributeFilter = advancedFilter_.attributeFilter;
    options.scanCache = scanCache_;
    options.bypassScanCache = bypassScanCache;
    options.ignoreFolderStructure = ui_.ignoreFolderStructureCheck && ui_.ignoreFolderStructureCheck->isChecked();
    options.alignmentOverrides = alignmentOverrides_;
    options.modifiedTimeToleranceSeconds = ui_.modifiedTimeToleranceSpin
        ? ui_.modifiedTimeToleranceSpin->value() : 2;
    options.includePatterns = ui_.includeEdit ? splitPatterns(ui_.includeEdit->text()) : QStringList{};
    options.excludePatterns = ui_.excludeEdit ? splitPatterns(ui_.excludeEdit->text()) : QStringList{};
    if (options.includePatterns.isEmpty()) {
        options.includePatterns << i18n::tr("*");
    }
    return options;
}

void FolderSessionCodec::saveSnapshot(bool rightSide,
                                      bool isBusy,
                                      const std::function<void(bool)>& setRunning)
{
    if (isBusy) return;
    QLineEdit* edit = rightSide ? ui_.rightEdit : ui_.leftEdit;
    const QString root = edit ? edit->text().trimmed() : QString();
    if (root.isEmpty() || !QFileInfo(root).isDir()) {
        QMessageBox::warning(ui_.hostWidget, i18n::tr("无法生成快照"),
                             i18n::tr("请先在%1选择一个有效的本地文件夹。").arg(rightSide ? i18n::tr("右侧") : i18n::tr("左侧")));
        return;
    }
    const QString defaultDir = workflowux::smartDialogDir(root, QString(), QStringLiteral("folder_snapshot"));
    const QString defaultFile = QDir(defaultDir).filePath(QDir(root).dirName() + QStringLiteral(".bfcsnap"));
    const QString outPath = QFileDialog::getSaveFileName(
        ui_.hostWidget, i18n::tr("保存目录快照"), defaultFile,
        i18n::tr("目录快照 (*.bfcsnap);;所有文件 (*.*)"));
    if (outPath.isEmpty()) return;
    workflowux::rememberDialogDir(QStringLiteral("folder_snapshot"), outPath);
    foldercompare::FolderCompareOptions opts;
    opts.includeHidden = ui_.hiddenCheck && ui_.hiddenCheck->isChecked();
    opts.compareEmptyDirs = ui_.emptyDirsCheck && ui_.emptyDirsCheck->isChecked();
    opts.includePatterns = ui_.includeEdit ? splitPatterns(ui_.includeEdit->text()) : QStringList{};
    opts.excludePatterns = ui_.excludeEdit ? splitPatterns(ui_.excludeEdit->text()) : QStringList{};
    if (opts.includePatterns.isEmpty()) opts.includePatterns << i18n::tr("*");

    if (ui_.progressBar) ui_.progressBar->setRange(0, 0);
    if (ui_.statusLabel) ui_.statusLabel->setText(i18n::tr("正在后台生成目录快照（含 CRC32）..."));
    if (setRunning) setRunning(true);
    QPointer<FolderSessionCodec> self(this);
    snapshotTaskHost_->start(
        [root, outPath, opts](const std::atomic_bool& canceled,
                              const comparetask::AsyncTaskHost::ProgressReporter&) -> comparetask::AsyncTaskOutcome {
            QString err;
            const bool ok = foldercompare::saveFolderSnapshot(
                root, outPath, opts, &err,
                [&canceled]() { return canceled.load(std::memory_order_relaxed); });
            if (canceled.load(std::memory_order_relaxed)) return {false, true, QString()};
            return {ok, false, err};
        },
        [self, outPath, setRunning](const comparetask::AsyncTaskOutcome& outcome) {
            if (!self) return;
            if (self->ui_.progressBar) {
                self->ui_.progressBar->setRange(0, 1000);
                self->ui_.progressBar->setValue(outcome.ok ? 1000 : 0);
            }
            if (setRunning) setRunning(false);
            if (outcome.canceled) {
                if (self->ui_.statusLabel) self->ui_.statusLabel->setText(i18n::tr("生成目录快照已取消。"));
                return;
            }
            if (!outcome.ok) {
                if (self->ui_.statusLabel) self->ui_.statusLabel->setText(i18n::tr("保存目录快照失败：") + outcome.error);
                QMessageBox::warning(self->ui_.hostWidget, i18n::tr("保存快照失败"), outcome.error);
                return;
            }
            if (self->ui_.statusLabel) self->ui_.statusLabel->setText(i18n::tr("已保存目录快照（含 CRC32）：") + outPath);
            if (self->ui_.hostWidget) {
                ToastWidget::showToast(self->ui_.hostWidget, i18n::tr("目录快照已保存：") + QFileInfo(outPath).fileName());
            }
        });
}

void FolderSessionCodec::loadSnapshot(
    bool rightSide,
    bool isBusy,
    const std::function<void(bool, const QString&)>& setInputPath,
    const std::function<void()>& startCompare)
{
    if (isBusy) return;
    const QString curPath = rightSide
        ? (ui_.rightEdit ? ui_.rightEdit->text() : QString())
        : (ui_.leftEdit ? ui_.leftEdit->text() : QString());
    const QString peerPath = rightSide
        ? (ui_.leftEdit ? ui_.leftEdit->text() : QString())
        : (ui_.rightEdit ? ui_.rightEdit->text() : QString());
    const QString snapPath = workflowux::browseOpenFile(
        ui_.hostWidget, i18n::tr("选择目录快照 (.bfcsnap)"), curPath, peerPath,
        QStringLiteral("folder_snapshot"), i18n::tr("目录快照 (*.bfcsnap);;所有文件 (*.*)"));
    if (snapPath.isEmpty()) return;
    if (setInputPath) setInputPath(rightSide, snapPath);
    if (ui_.leftEdit && ui_.rightEdit
        && !ui_.leftEdit->text().trimmed().isEmpty()
        && !ui_.rightEdit->text().trimmed().isEmpty()
        && startCompare) {
        startCompare();
    }
}

QVector<foldercompare::FolderEntry> FolderSessionCodec::filteredEntries(
    const QVector<foldercompare::FolderEntry>& entries,
    FolderResultModel* model) const
{
    QVector<foldercompare::FolderEntry> filtered;
    for (int i = 0; i < entries.size(); ++i) {
        if (!model || model->matchesEntry(entries.at(i))) {
            filtered.append(entries.at(i));
        }
    }
    return filtered;
}

void FolderSessionCodec::exportReport(const QVector<foldercompare::FolderEntry>& entries,
                                      FolderResultModel* model,
                                      const QString& leftRoot,
                                      const QString& rightRoot) const
{
    if (entries.isEmpty()) return;
    const QString path = QFileDialog::getSaveFileName(ui_.hostWidget,
                                                       i18n::tr("导出文件夹比较报告"),
                                                       i18n::tr("folder-comparison.html"),
                                                       i18n::tr("HTML 报告 (*.html);;CSV 文件 (*.csv)"));
    if (path.isEmpty()) return;
    const QVector<foldercompare::FolderEntry> filtered = filteredEntries(entries, model);
    QString error;
    const QString lowerPath = path.toLower();
    const bool isHtml = lowerPath.endsWith(QLatin1String(".html"))
        || lowerPath.endsWith(QLatin1String(".htm"));
    const bool ok = isHtml
        ? foldercompare::saveFolderReportHtml(path, leftRoot, rightRoot, filtered, &error)
        : foldercompare::saveFolderReportCsv(path, leftRoot, rightRoot, filtered, &error);
    if (!ok) {
        QMessageBox::warning(ui_.hostWidget, i18n::tr("导出失败"), error);
        return;
    }
    if (ui_.statusLabel) {
        ui_.statusLabel->setText(i18n::tr("已导出 ")
                                 + QString::number(filtered.size())
                                 + i18n::tr(" 个文件夹比较结果：")
                                 + path);
    }
}

bool FolderSessionCodec::exportPdfReport(const QVector<foldercompare::FolderEntry>& entries,
                                         FolderResultModel* model,
                                         const QString& leftRoot,
                                         const QString& rightRoot,
                                         const QString& path,
                                         QString* error) const
{
    if (entries.isEmpty()) {
        if (error) *error = i18n::tr("当前没有可导出的文件夹比较结果。");
        return false;
    }
    const QVector<foldercompare::FolderEntry> filtered = filteredEntries(entries, model);
    printbus::PrintJob job;
    job.title = i18n::tr("文件夹比较报告");
    job.html = foldercompare::buildFolderReportHtml(leftRoot, rightRoot, filtered);
    job.suggestedPdfName = QStringLiteral("Compare_Folder_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void FolderSessionCodec::printPreview(const QVector<foldercompare::FolderEntry>& entries,
                                      FolderResultModel* model,
                                      const QString& leftRoot,
                                      const QString& rightRoot) const
{
    if (entries.isEmpty()) {
        if (ui_.statusLabel) ui_.statusLabel->setText(i18n::tr("请先完成文件夹比较再进行打印预览。"));
        return;
    }
    const QVector<foldercompare::FolderEntry> filtered = filteredEntries(entries, model);
    printbus::PrintJob job;
    job.title = i18n::tr("文件夹比较报告");
    job.html = foldercompare::buildFolderReportHtml(leftRoot, rightRoot, filtered);
    job.suggestedPdfName = QStringLiteral("Compare_Folder_Report.pdf");
    printbus::preview(ui_.hostWidget, job);
}

void FolderSessionCodec::promptExportPdf(const QVector<foldercompare::FolderEntry>& entries,
                                         FolderResultModel* model,
                                         const QString& leftRoot,
                                         const QString& rightRoot) const
{
    if (entries.isEmpty()) {
        if (ui_.statusLabel) ui_.statusLabel->setText(i18n::tr("请先完成文件夹比较再导出 PDF。"));
        return;
    }
    const QVector<foldercompare::FolderEntry> filtered = filteredEntries(entries, model);
    printbus::PrintJob job;
    job.title = i18n::tr("文件夹比较报告");
    job.html = foldercompare::buildFolderReportHtml(leftRoot, rightRoot, filtered);
    job.suggestedPdfName = QStringLiteral("Compare_Folder_Report.pdf");
    QString savedPath;
    if (printbus::promptExportPdf(ui_.hostWidget, job, &savedPath) && ui_.statusLabel) {
        ui_.statusLabel->setText(i18n::tr("文件夹比较 PDF 已保存：") + QDir::toNativeSeparators(savedPath));
    }
}

bool FolderSessionCodec::exportCascadeHtmlReportTo(
    const QVector<foldercompare::FolderEntry>& entries,
    FolderResultModel* model,
    const QString& leftRoot,
    const QString& rightRoot,
    const QString& path,
    QString* error) const
{
    if (entries.isEmpty()) {
        if (error) *error = i18n::tr("当前没有可导出的文件夹比较结果。");
        return false;
    }
    return foldercompare::saveFolderCascadeReportHtml(
        path, leftRoot, rightRoot, filteredEntries(entries, model),
        foldercompare::CascadeHtmlOptions(), nullptr, error);
}

bool FolderSessionCodec::exportFolderPatchTo(
    const QVector<foldercompare::FolderEntry>& entries,
    FolderResultModel* model,
    const QString&,
    const QString&,
    const QString& path,
    QString* error) const
{
    if (entries.isEmpty()) {
        if (error) *error = i18n::tr("当前没有可导出补丁的文件夹比较结果。");
        return false;
    }
    return foldercompare::saveFolderUnifiedPatch(
        path, filteredEntries(entries, model), foldercompare::FolderPatchOptions(), nullptr, error);
}

void FolderSessionCodec::promptExportCascadeHtml(
    const QVector<foldercompare::FolderEntry>& entries,
    FolderResultModel* model,
    const QString& leftRoot,
    const QString& rightRoot,
    bool isBusy,
    const std::function<void(bool)>& setRunning)
{
    if (isBusy || entries.isEmpty()) return;
    const QString path = QFileDialog::getSaveFileName(
        ui_.hostWidget, i18n::tr("导出文件夹级联 HTML 报告"),
        i18n::tr("folder-cascade-report.html"), i18n::tr("HTML 报告 (*.html)"));
    if (path.isEmpty()) return;

    const QVector<foldercompare::FolderEntry> filtered = filteredEntries(entries, model);
    auto summaryBox = std::make_shared<foldercompare::CascadeHtmlSummary>();
    auto errBox = std::make_shared<QString>();
    if (ui_.progressBar) ui_.progressBar->setRange(0, 0);
    if (ui_.statusLabel) ui_.statusLabel->setText(i18n::tr("正在生成级联 HTML 报告（含子文件文本差异）..."));
    QPointer<FolderSessionCodec> self(this);
    snapshotTaskHost_->start(
        [path, leftRoot, rightRoot, filtered, summaryBox, errBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            const bool ok = foldercompare::saveFolderCascadeReportHtml(
                path, leftRoot, rightRoot, filtered,
                foldercompare::CascadeHtmlOptions(),
                summaryBox.get(), errBox.get(),
                [&canceled]() { return canceled.load(std::memory_order_acquire); });
            comparetask::AsyncTaskOutcome out;
            out.ok = ok;
            out.canceled = summaryBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = errBox->isEmpty() ? i18n::tr("无法生成级联 HTML 报告。") : *errBox;
            return out;
        },
        [self, path, summaryBox, setRunning](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            if (self->ui_.progressBar) {
                self->ui_.progressBar->setRange(0, 1000);
                self->ui_.progressBar->setValue(1000);
            }
            if (setRunning) setRunning(false);
            if (out.canceled) {
                if (self->ui_.statusLabel) self->ui_.statusLabel->setText(i18n::tr("生成级联 HTML 报告已取消。"));
            } else if (!out.ok) {
                QMessageBox::warning(self->ui_.hostWidget, i18n::tr("导出失败"), out.error);
                if (self->ui_.statusLabel) self->ui_.statusLabel->setText(out.error);
            } else if (self->ui_.statusLabel) {
                self->ui_.statusLabel->setText(
                    i18n::tr("已导出级联 HTML 报告（内嵌 %1 个文本文件差异）：%2")
                        .arg(summaryBox->embeddedFileDiffs)
                        .arg(QDir::toNativeSeparators(path)));
            }
        });
    if (setRunning) setRunning(true);
}

void FolderSessionCodec::promptExportFolderPatch(
    const QVector<foldercompare::FolderEntry>& entries,
    FolderResultModel* model,
    const QString&,
    const QString&,
    bool isBusy,
    const std::function<void(bool)>& setRunning)
{
    if (isBusy || entries.isEmpty()) return;
    const QString path = QFileDialog::getSaveFileName(
        ui_.hostWidget, i18n::tr("导出多文件差异补丁 (.patch)"),
        i18n::tr("folder-changes.patch"), i18n::tr("补丁文件 (*.patch *.diff)"));
    if (path.isEmpty()) return;

    const QVector<foldercompare::FolderEntry> filtered = filteredEntries(entries, model);
    auto summaryBox = std::make_shared<foldercompare::FolderPatchSummary>();
    auto errBox = std::make_shared<QString>();
    if (ui_.progressBar) ui_.progressBar->setRange(0, 0);
    if (ui_.statusLabel) ui_.statusLabel->setText(i18n::tr("正在生成文件夹多文件差异补丁..."));
    QPointer<FolderSessionCodec> self(this);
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
            out.error = errBox->isEmpty() ? i18n::tr("无法生成多文件差异补丁。") : *errBox;
            return out;
        },
        [self, path, summaryBox, setRunning](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            if (self->ui_.progressBar) {
                self->ui_.progressBar->setRange(0, 1000);
                self->ui_.progressBar->setValue(1000);
            }
            if (setRunning) setRunning(false);
            if (out.canceled) {
                if (self->ui_.statusLabel) self->ui_.statusLabel->setText(i18n::tr("导出多文件补丁已取消。"));
            } else if (!out.ok) {
                QMessageBox::warning(self->ui_.hostWidget, i18n::tr("导出补丁失败"), out.error);
                if (self->ui_.statusLabel) self->ui_.statusLabel->setText(out.error);
            } else if (self->ui_.statusLabel) {
                self->ui_.statusLabel->setText(
                    i18n::tr("已导出多文件补丁（包含 %1 个文本文件，跳过 %2 个二进制/大文件）：%3")
                        .arg(summaryBox->patchedFiles)
                        .arg(summaryBox->skippedBinaryFiles + summaryBox->skippedLargeFiles)
                        .arg(QDir::toNativeSeparators(path)));
            }
        });
    if (setRunning) setRunning(true);
}
