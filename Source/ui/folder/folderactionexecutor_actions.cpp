#include "folderactionexecutor.h"

#include "archivecomparer.h"
#include "asynctaskhost.h"
#include "folderarchiveops.h"
#include "folderbatchrenamedialog.h"
#include "folderrename.h"
#include "folderresultmodel.h"
#include "foldersync.h"
#include "foldertouchdialog.h"
#include "foldertreecontroller.h"
#include "pairedresultview.h"
#include "i18n.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMetaObject>
#include <QMutex>
#include <QMutexLocker>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QTableView>
#include <QTemporaryDir>
#include <QWaitCondition>

#include <atomic>

using namespace foldercommon;
using folderarchiveops::VirtualArchiveCopyOp;
using folderarchiveops::resolveTargetArchiveInRoot;
using folderarchiveops::splitVirtualArchivePath;

void FolderActionExecutor::renameSelected(bool onRight)
{
    if ((ctx_.isBusy && ctx_.isBusy()) || !ctx_.tree || !ctx_.pairedResults
        || !ctx_.pairedResults->leftView() || !ctx_.pairedResults->leftView()->selectionModel()) {
        return;
    }
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    const auto& entries = ctx_.tree->entries();
    QVector<foldercompare::FolderEntry> targets;
    const QVector<int> sel = ctx_.tree->selectedIndices();
    for (int entryIndex : sel) {
        const foldercompare::FolderEntry& entry = entries.at(entryIndex);
        const QString source = onRight ? entry.rightPath : entry.leftPath;
        if (!source.isEmpty()) targets.append(entry);
    }
    if (targets.isEmpty()) {
        QMessageBox::information(ctx_.hostWidget,
                                 i18n::tr("没有可重命名文件"),
                                 i18n::tr("所选结果在指定侧没有普通文件。"));
        return;
    }
    if (targets.size() > 1) {
        BatchRenameDialog dialog(targets, onRight, roots.first, roots.second, ctx_.hostWidget);
        if (dialog.exec() != QDialog::Accepted) return;
        startOperationPlan(dialog.plan(), QString(), false, true);
        return;
    }
    const foldercompare::FolderEntry& entry = targets.first();
    const QString source = onRight ? entry.rightPath : entry.leftPath;
    bool accepted = false;
    const QString currentName = QFileInfo(source).fileName();
    const QString newName = QInputDialog::getText(
        ctx_.hostWidget,
        onRight ? i18n::tr("重命名右侧文件") : i18n::tr("重命名左侧文件"),
        i18n::tr("新文件名："),
        QLineEdit::Normal,
        currentName,
        &accepted).trimmed();
    if (!accepted) return;
    QString nameError;
    if (!folderrename::isValidName(newName, &nameError)) {
        QMessageBox::warning(ctx_.hostWidget, i18n::tr("文件名无效"), nameError);
        return;
    }
    if (newName == currentName) {
        QMessageBox::information(ctx_.hostWidget, i18n::tr("文件名未变化"), i18n::tr("新文件名与当前文件名相同。"));
        return;
    }
    folderoperation::Plan plan;
    plan.leftRoot = roots.first;
    plan.rightRoot = roots.second;
    folderoperation::Operation operation;
    operation.type = folderoperation::RenameFile;
    operation.sourcePath = source;
    operation.destinationPath = QFileInfo(source).dir().filePath(newName);
    operation.relativePath = entry.relativePath;
    plan.operations.append(operation);
    startOperationPlan(plan,
                       i18n::tr("将“%1”重命名为“%2”。\n目标已存在时会停止，不会覆盖。是否继续？")
                           .arg(currentName, newName),
                       true,
                       true);
}

bool FolderActionExecutor::beginInlineRename(int row, bool onRight)
{
    if ((ctx_.isBusy && ctx_.isBusy()) || !ctx_.tree || !ctx_.tree->model() || !ctx_.pairedResults) {
        return false;
    }
    FolderResultModel* model = ctx_.tree->model();
    const auto& entries = ctx_.tree->entries();
    if (row < 0 || row >= model->rowCount()) return false;
    const QModelIndex idx0 = model->index(row, 0);
    const int entryIndex = idx0.data(Qt::UserRole).toInt();
    if (entryIndex < 0 || entryIndex >= entries.size()) return false;
    const foldercompare::FolderEntry& entry = entries.at(entryIndex);
    if (entry.isDirectory) return false;
    const QString targetPath = onRight ? entry.rightPath : entry.leftPath;
    if (targetPath.isEmpty() || isVirtualPath(targetPath)) {
        if (ctx_.statusLabel) ctx_.statusLabel->setText(i18n::tr("当前侧没有可原地重命名的本地文件。"));
        return false;
    }
    QTableView* view = onRight ? ctx_.pairedResults->rightView() : ctx_.pairedResults->leftView();
    if (!view) return false;
    model->armInlineEdit(row, onRight ? 2 : 1);
    const QModelIndex editIdx = model->index(row, 1);
    view->setFocus();
    view->setCurrentIndex(editIdx);
    view->edit(editIdx);
    if (!view->viewport() || !view->viewport()->findChild<QLineEdit*>()) {
        model->disarmInlineEdit();
        return false;
    }
    return true;
}

void FolderActionExecutor::commitInlineRename(int entryIndex, bool onRight, const QString& newName)
{
    if ((ctx_.isBusy && ctx_.isBusy()) || !ctx_.tree) return;
    const auto& entries = ctx_.tree->entries();
    if (entryIndex < 0 || entryIndex >= entries.size()) return;
    const foldercompare::FolderEntry& entry = entries.at(entryIndex);
    if (entry.isDirectory) return;
    const QString source = onRight ? entry.rightPath : entry.leftPath;
    if (source.isEmpty() || isVirtualPath(source)) return;
    const QString currentName = QFileInfo(source).fileName();
    const QString trimmed = newName.trimmed();
    if (trimmed.isEmpty() || trimmed == currentName) return;

    QString nameError;
    if (!folderrename::isValidName(trimmed, &nameError)) {
        if (ctx_.statusLabel) ctx_.statusLabel->setText(i18n::tr("重命名失败：") + nameError);
        QMessageBox::warning(ctx_.hostWidget, i18n::tr("文件名无效"), nameError);
        return;
    }
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    folderoperation::Plan plan;
    plan.leftRoot = roots.first;
    plan.rightRoot = roots.second;
    folderoperation::Operation op;
    op.type = folderoperation::RenameFile;
    op.sourcePath = source;
    op.destinationPath = QFileInfo(source).dir().filePath(trimmed);
    op.relativePath = entry.relativePath;
    plan.operations.append(op);
    startOperationPlan(plan, QString(), false, true);
}

void FolderActionExecutor::touchSelected()
{
    if ((ctx_.isBusy && ctx_.isBusy()) || !ctx_.tree) return;
    const auto& entries = ctx_.tree->entries();
    const QVector<int> indices = ctx_.tree->selectedIndices();
    int fileCount = 0;
    for (int idx : indices) {
        if (idx >= 0 && idx < entries.size() && !entries.at(idx).isDirectory) ++fileCount;
    }
    if (fileCount == 0) {
        QMessageBox::information(ctx_.hostWidget, i18n::tr("修改时间戳与属性"),
                                 i18n::tr("请先选择至少一个文件条目（目录本身不支持批量修改时间戳）。"));
        return;
    }

    FolderTouchDialog dlg(fileCount, ctx_.hostWidget);
    if (dlg.exec() != QDialog::Accepted) return;
    const FolderTouchOptions opts = dlg.options();
    if (opts.timeAction == FolderTouchOptions::TimeAction::Keep
        && opts.readOnlyAction == FolderTouchOptions::ReadOnlyAction::Keep) {
        return;
    }

    int updated = 0;
    QStringList errors;
    QStringList touchedRels;
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const bool affectLeft = opts.sideScope != FolderTouchOptions::SideScope::RightOnly;
    const bool affectRight = opts.sideScope != FolderTouchOptions::SideScope::LeftOnly;

    const auto applyToPath = [&](const QString& path, bool applyTime, qint64 targetMs) -> bool {
        if (path.isEmpty()) return false;
        bool changed = false;
        QString err;
        if (opts.readOnlyAction == FolderTouchOptions::ReadOnlyAction::ClearReadOnly) {
            if (foldercompare::setFileReadOnly(path, false, &err)) changed = true;
            else errors << err;
        }
        if (applyTime) {
            if (foldercompare::touchFile(path, targetMs, &err)) changed = true;
            else errors << err;
        }
        if (opts.readOnlyAction == FolderTouchOptions::ReadOnlyAction::SetReadOnly) {
            if (foldercompare::setFileReadOnly(path, true, &err)) changed = true;
            else errors << err;
        }
        return changed;
    };

    for (int idx : indices) {
        if (idx < 0 || idx >= entries.size()) continue;
        const foldercompare::FolderEntry& e = entries.at(idx);
        if (e.isDirectory) continue;
        bool entryChanged = false;
        if (opts.timeAction == FolderTouchOptions::TimeAction::CopyLeftToRight) {
            if (!e.leftPath.isEmpty() && !e.rightPath.isEmpty() && e.leftModifiedMs >= 0) {
                if (applyToPath(e.rightPath, true, e.leftModifiedMs)) { ++updated; entryChanged = true; }
            }
        } else if (opts.timeAction == FolderTouchOptions::TimeAction::CopyRightToLeft) {
            if (!e.leftPath.isEmpty() && !e.rightPath.isEmpty() && e.rightModifiedMs >= 0) {
                if (applyToPath(e.leftPath, true, e.rightModifiedMs)) { ++updated; entryChanged = true; }
            }
        } else {
            const bool applyTime = (opts.timeAction != FolderTouchOptions::TimeAction::Keep);
            const qint64 targetMs = (opts.timeAction == FolderTouchOptions::TimeAction::SetCustom)
                ? opts.customMs : nowMs;
            if (affectLeft && !e.leftPath.isEmpty()) {
                if (applyToPath(e.leftPath, applyTime, targetMs)) { ++updated; entryChanged = true; }
            }
            if (affectRight && !e.rightPath.isEmpty()) {
                if (applyToPath(e.rightPath, applyTime, targetMs)) { ++updated; entryChanged = true; }
            }
        }
        if (entryChanged && e.rightRelativePath.isEmpty()) {
            touchedRels.append(e.relativePath);
        }
    }
    if (!errors.isEmpty()) {
        QMessageBox::warning(ctx_.hostWidget, i18n::tr("部分时间戳/属性修改失败"),
                             errors.mid(0, 5).join(QLatin1Char('\n')));
    }
    if (updated > 0) {
        pendingPostRefreshStatus_ = i18n::tr("已更新 %1 个文件的时间戳/属性").arg(updated);
        const bool overridesEmpty = !ctx_.alignmentOverridesEmpty || ctx_.alignmentOverridesEmpty();
        if (!touchedRels.isEmpty() && overridesEmpty && touchedRels.size() <= 200) {
            if (ctx_.requestRefreshPaths) ctx_.requestRefreshPaths(touchedRels, {});
        } else if (ctx_.requestCompare) {
            ctx_.requestCompare();
        }
    }
}

bool FolderActionExecutor::copyRel(const QString& relPath, bool toRight, QString* error)
{
    if (ctx_.isBusy && ctx_.isBusy()) {
        if (error) *error = i18n::tr("父文件夹正在运行任务，请稍后再试。");
        return false;
    }
    if (!ctx_.tree) {
        if (error) *error = i18n::tr("未初始化结果模型。");
        return false;
    }
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    auto& entries = ctx_.tree->entries();
    const QString normRel = QDir::fromNativeSeparators(relPath.trimmed());
    int entryIndex = -1;
    for (int i = 0; i < entries.size(); ++i) {
        if (!entries.at(i).isDirectory
            && QString::compare(QDir::fromNativeSeparators(entries.at(i).relativePath),
                                normRel, Qt::CaseInsensitive) == 0) {
            entryIndex = i;
            break;
        }
    }
    if (entryIndex < 0) {
        if (error) *error = i18n::tr("未在当前文件夹结果中找到目标文件。");
        return false;
    }
    foldercompare::FolderEntry& entry = entries[entryIndex];
    const QString source = toRight ? entry.leftPath : entry.rightPath;
    if (source.isEmpty()) {
        if (error) {
            *error = toRight ? i18n::tr("左侧不存在该文件，无法复制到右侧。")
                             : i18n::tr("右侧不存在该文件，无法复制到左侧。");
        }
        return false;
    }
    const QString existingTarget = toRight ? entry.rightPath : entry.leftPath;
    const QString targetRel = (toRight && !entry.rightRelativePath.isEmpty())
        ? entry.rightRelativePath : entry.relativePath;
    const QString dest = !existingTarget.isEmpty()
        ? existingTarget
        : QDir(toRight ? roots.second : roots.first).filePath(targetRel);
    folderoperation::Plan plan;
    plan.leftRoot = roots.first;
    plan.rightRoot = roots.second;
    folderoperation::Operation op;
    op.type = folderoperation::CopyFile;
    op.sourcePath = source;
    op.destinationPath = dest;
    op.relativePath = targetRel;
    op.expectedSize = toRight ? entry.leftSize : entry.rightSize;
    op.expectedModifiedMs = toRight ? entry.leftModifiedMs : entry.rightModifiedMs;
    if (toRight) {
        op.targetSize = entry.rightPath.isEmpty() ? -1 : entry.rightSize;
        op.targetModifiedMs = entry.rightModifiedMs;
    } else {
        op.targetSize = entry.leftPath.isEmpty() ? -1 : entry.leftSize;
        op.targetModifiedMs = entry.leftModifiedMs;
    }
    plan.operations.append(op);
    QString planError;
    if (!folderoperation::preparePlan(&plan, &planError)) {
        if (error) *error = planError;
        return false;
    }
    const folderoperation::Result res = folderoperation::executePlan(&plan, QString(), 1024 * 1024);
    if (!res.ok) {
        if (error) *error = res.error.isEmpty() ? i18n::tr("复制失败。") : res.error;
        return false;
    }
    if (ctx_.invalidateScanCache) ctx_.invalidateScanCache();
    const QFileInfo dstInfo(dest);
    if (toRight) {
        entry.rightPath = dest;
        entry.rightSize = dstInfo.size();
        entry.rightModifiedMs = dstInfo.lastModified().toMSecsSinceEpoch();
    } else {
        entry.leftPath = dest;
        entry.leftSize = dstInfo.size();
        entry.leftModifiedMs = dstInfo.lastModified().toMSecsSinceEpoch();
    }
    entry.status = foldercompare::Equal;
    entry.detail.clear();
    ctx_.tree->model()->refreshModel();
    ctx_.tree->refreshTable();
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                      + (toRight ? i18n::tr("子会话已复制到右侧：") : i18n::tr("子会话已复制到左侧："))
                                      + entry.relativePath);
    }
    return true;
}

QString FolderActionExecutor::resolveVirtualPath(const QString& rawPath,
                                                 bool* isSnapshotOut,
                                                 QString* error)
{
    if (isSnapshotOut) *isSnapshotOut = false;
    if (rawPath.isEmpty()) return QString();

    const int hashPos = rawPath.indexOf(QLatin1Char('#'));
    if (hashPos > 0) {
        const QString snapPrefix = rawPath.left(hashPos);
        if (foldercompare::isSnapshotPath(snapPrefix)) {
            if (isSnapshotOut) *isSnapshotOut = true;
            return QString();
        }
    }

    const int bangPos = rawPath.indexOf(QLatin1Char('!'));
    if (bangPos > 0) {
        const QString archivePath = rawPath.left(bangPos);
        const QString innerPath = rawPath.mid(bangPos + 1);
        if (archivecompare::isSupportedArchivePath(archivePath) && !innerPath.isEmpty()) {
            if (!virtualExtractDir_ || !virtualExtractDir_->isValid()) {
                virtualExtractDir_ = std::make_unique<QTemporaryDir>(
                    QDir::tempPath() + QStringLiteral("/Compare_folder_arch_XXXXXX"));
            }
            if (!virtualExtractDir_->isValid()) {
                if (error) *error = i18n::tr("无法创建归档预览临时目录。");
                return QString();
            }
            static quint64 extractCounter = 0;
            const QString leafName = QFileInfo(innerPath).fileName();
            const QString subDir = virtualExtractDir_->filePath(
                QStringLiteral("item_%1").arg(++extractCounter));
            QDir().mkpath(subDir);
            const QString outFile = QDir(subDir).filePath(
                leafName.isEmpty() ? QStringLiteral("entry.bin") : leafName);
            constexpr quint64 kMaxExtractBytes = 64ull * 1024ull * 1024ull;
            if (!archivecompare::extractEntry(archivePath, innerPath, outFile, kMaxExtractBytes, error)) {
                return QString();
            }
            QFile::setPermissions(outFile, QFileDevice::ReadOwner | QFileDevice::ReadUser);
            return outFile;
        }
    }
    return rawPath;
}

QString FolderActionExecutor::takePendingPostRefreshStatus()
{
    const QString result = pendingPostRefreshStatus_;
    pendingPostRefreshStatus_.clear();
    return result;
}

void FolderActionExecutor::clearPendingSyncState()
{
    pendingSaveSyncState_ = false;
    pendingSyncLeftRoot_.clear();
    pendingSyncRightRoot_.clear();
}

void FolderActionExecutor::handlePostCompareSyncState(
    const QVector<foldercompare::FolderEntry>& entries,
    const QString& leftRoot,
    const QString& rightRoot)
{
    if (!pendingSaveSyncState_) return;
    pendingSaveSyncState_ = false;
    const QString cleanLeft = QDir::cleanPath(QFileInfo(leftRoot).absoluteFilePath());
    const QString cleanRight = QDir::cleanPath(QFileInfo(rightRoot).absoluteFilePath());
    const QString targetLeft = QDir::cleanPath(QFileInfo(pendingSyncLeftRoot_).absoluteFilePath());
    const QString targetRight = QDir::cleanPath(QFileInfo(pendingSyncRightRoot_).absoluteFilePath());
    pendingSyncLeftRoot_.clear();
    pendingSyncRightRoot_.clear();
    if (cleanLeft.compare(targetLeft, Qt::CaseInsensitive) != 0
        || cleanRight.compare(targetRight, Qt::CaseInsensitive) != 0) {
        return;
    }
    const foldersync::SyncState state =
        foldersync::captureSyncState(entries, leftRoot, rightRoot, false);
    QString saveError;
    const QString statePath = foldersync::syncStatePath(leftRoot, rightRoot);
    if (foldersync::saveSyncState(statePath, state, &saveError)) {
        if (ctx_.logView) {
            ctx_.logView->appendPlainText(
                QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                + i18n::tr("已更新双向同步基线状态（%1 项）。").arg(state.entries.size()));
        }
    } else if (ctx_.logView) {
        ctx_.logView->appendPlainText(
            QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
            + i18n::tr("保存双向同步基线失败：%1").arg(saveError));
    }
}
