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
#include "formatutils.h"
#include "pairedresultview.h"
#include "i18n.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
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

struct FolderActionExecutor::OperationPauseGate {
    QMutex mutex;
    QWaitCondition cv;
    std::atomic_bool paused{false};
    std::atomic_bool canceled{false};

    void requestPause()
    {
        QMutexLocker locker(&mutex);
        paused.store(true, std::memory_order_release);
    }

    void resume()
    {
        QMutexLocker locker(&mutex);
        paused.store(false, std::memory_order_release);
        cv.wakeAll();
    }

    void cancel()
    {
        QMutexLocker locker(&mutex);
        canceled.store(true, std::memory_order_release);
        paused.store(false, std::memory_order_release);
        cv.wakeAll();
    }
};

struct FolderActionExecutor::OperationErrorGate {
    QMutex mutex;
    QWaitCondition cv;
    bool waiting = false;
    bool canceled = false;
    folderoperation::ErrorResolution resolution = folderoperation::ErrorResolution::Abort;
    QPointer<QMessageBox> activeDialog;

    void cancel()
    {
        QPointer<QMessageBox> dlg;
        {
            QMutexLocker locker(&mutex);
            canceled = true;
            waiting = false;
            resolution = folderoperation::ErrorResolution::Abort;
            dlg = activeDialog;
            cv.wakeAll();
        }
        if (dlg) dlg->reject();
    }
};

FolderActionExecutor::FolderActionExecutor(QObject* parent)
    : QObject(parent),
      operationTaskHost_(new comparetask::AsyncTaskHost(this))
{
}

FolderActionExecutor::~FolderActionExecutor()
{
    cancelAndWait();
}

void FolderActionExecutor::attachContext(const FolderActionContext& ctx)
{
    ctx_ = ctx;
}

bool FolderActionExecutor::isRunning() const
{
    return operationTaskHost_ && operationTaskHost_->isRunning();
}

void FolderActionExecutor::requestCancel()
{
    if (operationPause_) operationPause_->cancel();
    if (operationErrorGate_) operationErrorGate_->cancel();
    if (operationTaskHost_) operationTaskHost_->requestCancel();
}

void FolderActionExecutor::cancelAndWait()
{
    if (operationPause_) operationPause_->cancel();
    if (operationErrorGate_) operationErrorGate_->cancel();
    if (operationTaskHost_) operationTaskHost_->cancelAndWait();
}

void FolderActionExecutor::setErrorResolver(folderoperation::ErrorCallback resolver)
{
    errorResolver_ = std::move(resolver);
}

void FolderActionExecutor::startCopy(bool toRight)
{
    if ((ctx_.isBusy && ctx_.isBusy()) || !ctx_.tree) return;
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    const QString leftRoot = roots.first;
    const QString rightRoot = roots.second;
    if (foldercompare::isSnapshotPath(leftRoot) || foldercompare::isSnapshotPath(rightRoot)) {
        if (ctx_.statusLabel) {
            ctx_.statusLabel->setText(i18n::tr("目录快照（.bfcsnap）仅记录元数据与校验和，不支持跨侧复制文件。"));
        }
        return;
    }
    const auto& entries = ctx_.tree->entries();

    folderoperation::Plan plan;
    plan.leftRoot = leftRoot;
    plan.rightRoot = rightRoot;
    QVector<VirtualArchiveCopyOp> archiveOps;
    const QVector<int> sel = ctx_.tree->selectedIndices();
    for (int entryIndex : sel) {
        const foldercompare::FolderEntry& entry = entries.at(entryIndex);
        if (entry.isDirectory) continue;
        const QString source = toRight ? entry.leftPath : entry.rightPath;
        const QString existingTarget = toRight ? entry.rightPath : entry.leftPath;
        if (source.isEmpty()) continue;
        const QString targetRel = (toRight && !entry.rightRelativePath.isEmpty())
            ? entry.rightRelativePath : entry.relativePath;

        QString srcArch, srcInner;
        const bool srcVirt = splitVirtualArchivePath(source, &srcArch, &srcInner);
        QString dstArch, dstInner;
        bool dstVirt = splitVirtualArchivePath(existingTarget, &dstArch, &dstInner);
        if (!dstVirt) {
            dstVirt = resolveTargetArchiveInRoot(
                toRight ? rightRoot : leftRoot, targetRel, &dstArch, &dstInner);
        }
        if (srcVirt || dstVirt) {
            VirtualArchiveCopyOp aop;
            aop.srcIsArchive = srcVirt;
            aop.dstIsArchive = dstVirt;
            aop.srcPath = srcVirt ? srcArch : source;
            aop.srcInner = srcInner;
            aop.dstPath = dstVirt ? dstArch
                                  : (!existingTarget.isEmpty()
                                         ? existingTarget
                                         : QDir(toRight ? rightRoot : leftRoot).filePath(targetRel));
            aop.dstInner = dstInner;
            aop.relPath = targetRel;
            archiveOps.append(aop);
            continue;
        }

        folderoperation::Operation operation;
        operation.type = folderoperation::CopyFile;
        operation.sourcePath = source;
        operation.destinationPath = !existingTarget.isEmpty()
            ? existingTarget
            : QDir(toRight ? rightRoot : leftRoot).filePath(targetRel);
        operation.relativePath = targetRel;
        operation.expectedSize = toRight ? entry.leftSize : entry.rightSize;
        operation.expectedModifiedMs = toRight ? entry.leftModifiedMs : entry.rightModifiedMs;
        if (toRight) {
            operation.targetSize = entry.rightPath.isEmpty() ? -1 : entry.rightSize;
            operation.targetModifiedMs = entry.rightModifiedMs;
        } else {
            operation.targetSize = entry.leftPath.isEmpty() ? -1 : entry.leftSize;
            operation.targetModifiedMs = entry.leftModifiedMs;
        }
        plan.operations.append(operation);
    }
    if (!archiveOps.isEmpty() && !plan.operations.isEmpty()) {
        QMessageBox::warning(
            ctx_.hostWidget,
            i18n::tr("不支持混合选择"),
            i18n::tr("当前同时选中了普通文件（%1 项）和压缩包内部条目（%2 项）。请分开选择后再执行复制，以免遗漏条目。")
                .arg(plan.operations.size())
                .arg(archiveOps.size()));
        return;
    }
    if (!archiveOps.isEmpty() && plan.operations.isEmpty()) {
        const auto answer = QMessageBox::question(
            ctx_.hostWidget,
            i18n::tr("确认归档条目复制"),
            i18n::tr("将跨侧写入 %1 个压缩包内部条目到%2（目标压缩包将原子更新）。是否继续？")
                .arg(archiveOps.size())
                .arg(toRight ? i18n::tr("右侧") : i18n::tr("左侧")),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes || (ctx_.isBusy && ctx_.isBusy())) return;
        if (ctx_.statusLabel) ctx_.statusLabel->setText(i18n::tr("正在后台更新压缩包条目..."));
        if (ctx_.progressBar) ctx_.progressBar->setRange(0, 0);
        auto errBox = std::make_shared<QString>();
        auto okCount = std::make_shared<int>(0);
        QPointer<FolderActionExecutor> self(this);
        operationTaskHost_->start(
            [archiveOps, errBox, okCount](const std::atomic_bool& cancel,
                                          const comparetask::AsyncTaskHost::ProgressReporter&) {
                return folderarchiveops::executeCopyBatch(archiveOps, cancel, errBox, okCount);
            },
            [self, errBox, okCount](const comparetask::AsyncTaskOutcome& out) {
                if (!self) return;
                if (self->ctx_.setRunning) self->ctx_.setRunning(false);
                if (self->ctx_.progressBar) self->ctx_.progressBar->setRange(0, 1000);
                if (out.canceled) {
                    if (*okCount > 0) {
                        if (self->ctx_.statusLabel)
                            self->ctx_.statusLabel->setText(i18n::tr("已取消压缩包条目写入（取消前已提交 %1 个条目），正在刷新...").arg(*okCount));
                        if (self->ctx_.requestCompare) self->ctx_.requestCompare();
                    } else if (self->ctx_.statusLabel) {
                        self->ctx_.statusLabel->setText(i18n::tr("已取消压缩包条目写入。"));
                    }
                    return;
                }
                if (!out.ok) {
                    const QString msg = (*okCount > 0)
                        ? out.error + i18n::tr("\n\n此前已成功提交 %1 个条目，已刷新视图。").arg(*okCount)
                        : out.error;
                    QMessageBox::warning(self->ctx_.hostWidget, i18n::tr("压缩包写入失败"), msg);
                    if (self->ctx_.statusLabel) self->ctx_.statusLabel->setText(i18n::tr("压缩包写入失败：") + out.error);
                    if (*okCount > 0 && self->ctx_.requestCompare) self->ctx_.requestCompare();
                    return;
                }
                if (self->ctx_.statusLabel)
                    self->ctx_.statusLabel->setText(i18n::tr("已完成 %1 个压缩包条目写入，正在刷新...").arg(*okCount));
                if (self->ctx_.requestCompare) self->ctx_.requestCompare();
            });
        if (ctx_.setRunning) ctx_.setRunning(true);
        return;
    }
    if (plan.operations.isEmpty()) {
        QMessageBox::information(ctx_.hostWidget,
                                 i18n::tr("没有可复制文件"),
                                 i18n::tr("所选结果在该方向没有可用的源文件。"));
        return;
    }

    startOperationPlan(
        plan,
        i18n::tr("将安全复制 ")
            + QString::number(plan.operations.size())
            + (toRight ? i18n::tr(" 个文件到右侧。") : i18n::tr(" 个文件到左侧。"))
            + i18n::tr("\n已存在的目标文件会被替换。是否继续？"),
        true,
        true);
}

void FolderActionExecutor::startCopyOperations(
    const QVector<foldercopy::CopyOperation>& operations,
    const QString& confirmationText,
    bool askConfirmation)
{
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    folderoperation::Plan plan;
    plan.leftRoot = roots.first;
    plan.rightRoot = roots.second;
    for (const foldercopy::CopyOperation& copy : operations) {
        folderoperation::Operation operation;
        operation.type = folderoperation::CopyFile;
        operation.sourcePath = copy.sourcePath;
        operation.destinationPath = copy.destinationPath;
        operation.relativePath = copy.relativePath;
        plan.operations.append(operation);
    }
    startOperationPlan(plan, confirmationText, askConfirmation, true);
}

void FolderActionExecutor::startTransferToExternalFolder(bool moveAction, bool rightSide)
{
    if ((ctx_.isBusy && ctx_.isBusy()) || !ctx_.tree) return;
    const QString title = moveAction
        ? i18n::tr("移动到外部文件夹（选择目标目录）")
        : i18n::tr("复制到外部文件夹（选择目标目录）");
    const QString destFolder = QFileDialog::getExistingDirectory(ctx_.hostWidget, title);
    if (destFolder.trimmed().isEmpty()) return;

    QMessageBox box(ctx_.hostWidget);
    box.setWindowTitle(moveAction ? i18n::tr("移动到外部文件夹") : i18n::tr("复制到外部文件夹"));
    box.setText(i18n::tr("目标文件夹：%1\n请选择导出目录结构方式：").arg(QDir::toNativeSeparators(destFolder)));
    QPushButton* keepBtn = box.addButton(i18n::tr("保留原目录结构"), QMessageBox::AcceptRole);
    box.addButton(i18n::tr("平铺到同一目录"), QMessageBox::ActionRole);
    QPushButton* cancelBtn = box.addButton(i18n::tr("取消"), QMessageBox::RejectRole);
    box.setDefaultButton(keepBtn);
    box.exec();
    if (box.clickedButton() == cancelBtn || !box.clickedButton()) return;
    const bool keepStructure = (box.clickedButton() == keepBtn);

    QString err;
    if (!transferSelectedToExternalFolder(destFolder, moveAction, rightSide, keepStructure, true, &err)
        && !err.isEmpty()) {
        QMessageBox::warning(ctx_.hostWidget,
                             moveAction ? i18n::tr("无法移动到外部文件夹") : i18n::tr("无法复制到外部文件夹"),
                             err);
    }
}

bool FolderActionExecutor::transferSelectedToExternalFolder(const QString& destFolder,
                                                            bool moveAction,
                                                            bool rightSide,
                                                            bool keepStructure,
                                                            bool askConfirmation,
                                                            QString* error)
{
    if ((ctx_.isBusy && ctx_.isBusy()) || !ctx_.tree) {
        if (error) *error = i18n::tr("当前文件夹任务正在运行，请等待结束后重试。");
        return false;
    }
    const QString cleanDest = QDir::cleanPath(destFolder.trimmed());
    if (cleanDest.isEmpty()) {
        if (error) *error = i18n::tr("目标文件夹路径为空。");
        return false;
    }
    const QFileInfo destInfo(cleanDest);
    if (destInfo.exists() && !destInfo.isDir()) {
        if (error) *error = i18n::tr("目标路径已存在且不是文件夹：%1").arg(cleanDest);
        return false;
    }
    if (!destInfo.exists() && !QDir().mkpath(cleanDest)) {
        if (error) *error = i18n::tr("无法创建目标文件夹：%1").arg(cleanDest);
        return false;
    }

    const auto& entries = ctx_.tree->entries();
    const QVector<int> sel = ctx_.tree->selectedIndices();
    bool effectiveRight = rightSide;
    if (sel.size() == 1 && sel.first() >= 0 && sel.first() < entries.size()) {
        const auto& single = entries.at(sel.first());
        if (effectiveRight && single.rightPath.isEmpty() && !single.leftPath.isEmpty()) {
            effectiveRight = false;
        } else if (!effectiveRight && single.leftPath.isEmpty() && !single.rightPath.isEmpty()) {
            effectiveRight = true;
        }
    }
    folderoperation::Plan plan;
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    plan.leftRoot = effectiveRight ? cleanDest : roots.first;
    plan.rightRoot = effectiveRight ? roots.second : cleanDest;

    QSet<QString> seenDestinations;
    int skippedVirtual = 0;
    for (int entryIndex : sel) {
        if (entryIndex < 0 || entryIndex >= entries.size()) continue;
        const foldercompare::FolderEntry& entry = entries.at(entryIndex);
        if (entry.isDirectory) continue;
        const QString source = effectiveRight ? entry.rightPath : entry.leftPath;
        if (source.isEmpty()) continue;
        if (isVirtualPath(source)) {
            ++skippedVirtual;
            continue;
        }
        const QString rel = (effectiveRight && !entry.rightRelativePath.isEmpty())
            ? entry.rightRelativePath : entry.relativePath;
        const QString targetRel = keepStructure ? rel : QFileInfo(source).fileName();
        const QString dstPath = QDir::cleanPath(QDir(cleanDest).filePath(targetRel));
        if (QString::compare(QDir::cleanPath(source), dstPath, Qt::CaseInsensitive) == 0) {
            continue;
        }
        const QString dstKey = dstPath.toCaseFolded();
        if (seenDestinations.contains(dstKey)) {
            if (error) {
                *error = i18n::tr("平铺导出检测到重名文件冲突（%1），请改选“保留原目录结构”以避免相互覆盖。")
                             .arg(QFileInfo(dstPath).fileName());
            }
            return false;
        }
        seenDestinations.insert(dstKey);

        folderoperation::Operation op;
        op.type = moveAction ? folderoperation::MoveFile : folderoperation::CopyFile;
        op.sourcePath = source;
        op.destinationPath = dstPath;
        op.relativePath = targetRel;
        op.expectedSize = effectiveRight ? entry.rightSize : entry.leftSize;
        op.expectedModifiedMs = effectiveRight ? entry.rightModifiedMs : entry.leftModifiedMs;
        const QFileInfo existingTarget(dstPath);
        if (existingTarget.exists() && existingTarget.isFile()) {
            op.targetSize = existingTarget.size();
            op.targetModifiedMs = existingTarget.lastModified().toMSecsSinceEpoch();
        } else {
            op.targetSize = -1;
            op.targetModifiedMs = -1;
        }
        plan.operations.append(op);
    }

    if (plan.operations.isEmpty()) {
        if (error) {
            *error = skippedVirtual > 0
                ? i18n::tr("选中项仅包含快照或压缩包内虚拟路径，暂不支持直接导出到外部文件夹。")
                : i18n::tr("当前选中项中没有可导出的本地文件。");
        }
        return false;
    }

    if (QFileInfo::exists(folderoperation::journalPath(plan.leftRoot, plan.rightRoot))) {
        if (error) {
            *error = i18n::tr("当前目标文件夹存在未完成的文件操作恢复记录，请先恢复或放弃后再试。");
        }
        return false;
    }

    QString prepErr;
    if (!folderoperation::preparePlan(&plan, &prepErr)) {
        if (error) *error = prepErr;
        return false;
    }

    const QString actionWord = moveAction ? i18n::tr("移动") : i18n::tr("复制");
    const QString modeWord = keepStructure ? i18n::tr("（保留目录结构）") : i18n::tr("（平铺到目标目录）");
    const QString confirmText = i18n::tr("将安全%1 %2 个文件到外部文件夹%3：\n%4\n已存在的目标文件会被替换。是否继续？")
        .arg(actionWord)
        .arg(plan.operations.size())
        .arg(modeWord, QDir::toNativeSeparators(cleanDest));
    startOperationPlan(plan, confirmText, askConfirmation, false);
    return true;
}

void FolderActionExecutor::startSelectedOperations(folderoperation::OperationType type,
                                                   bool onRight)
{
    if ((ctx_.isBusy && ctx_.isBusy()) || !ctx_.tree || !ctx_.pairedResults
        || !ctx_.pairedResults->leftView() || !ctx_.pairedResults->leftView()->selectionModel()) {
        return;
    }
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    const bool targetSnap = onRight
        ? foldercompare::isSnapshotPath(roots.second)
        : foldercompare::isSnapshotPath(roots.first);
    const bool peerSnap = onRight
        ? foldercompare::isSnapshotPath(roots.first)
        : foldercompare::isSnapshotPath(roots.second);
    if (targetSnap || (type == folderoperation::MoveFile && peerSnap)) {
        if (ctx_.statusLabel) {
            ctx_.statusLabel->setText(i18n::tr("目录快照（.bfcsnap）为只读基线，不支持移动或删除快照内条目。"));
        }
        return;
    }
    const auto& entries = ctx_.tree->entries();
    folderoperation::Plan plan;
    plan.leftRoot = roots.first;
    plan.rightRoot = roots.second;
    QVector<QPair<QString, QString>> archiveDeletes;
    const QVector<int> sel = ctx_.tree->selectedIndices();
    for (int entryIndex : sel) {
        const foldercompare::FolderEntry& entry = entries.at(entryIndex);
        if (entry.isDirectory) continue;
        const QString source = onRight ? entry.rightPath : entry.leftPath;
        if (source.isEmpty()) continue;
        QString archPath, innerPath;
        if (type == folderoperation::DeleteFile
            && splitVirtualArchivePath(source, &archPath, &innerPath)) {
            archiveDeletes.append({archPath, innerPath});
            continue;
        }
        folderoperation::Operation operation;
        operation.type = type;
        operation.sourcePath = source;
        operation.relativePath = entry.relativePath;
        operation.expectedSize = onRight ? entry.rightSize : entry.leftSize;
        operation.expectedModifiedMs = onRight ? entry.rightModifiedMs : entry.leftModifiedMs;
        if (type == folderoperation::MoveFile) {
            const QString targetRel = (!onRight && !entry.rightRelativePath.isEmpty())
                ? entry.rightRelativePath : entry.relativePath;
            const QString existingTarget = onRight ? entry.leftPath : entry.rightPath;
            operation.destinationPath = !existingTarget.isEmpty()
                ? existingTarget
                : QDir(onRight ? roots.first : roots.second).filePath(targetRel);
            operation.relativePath = targetRel;
            if (onRight) {
                operation.targetSize = entry.leftPath.isEmpty() ? -1 : entry.leftSize;
                operation.targetModifiedMs = entry.leftModifiedMs;
            } else {
                operation.targetSize = entry.rightPath.isEmpty() ? -1 : entry.rightSize;
                operation.targetModifiedMs = entry.rightModifiedMs;
            }
        }
        plan.operations.append(operation);
    }
    if (!archiveDeletes.isEmpty() && plan.operations.isEmpty()) {
        const auto answer = QMessageBox::question(
            ctx_.hostWidget,
            i18n::tr("确认删除压缩包条目"),
            i18n::tr("确定从%1压缩包中永久删除选中的 %2 个内部条目吗？")
                .arg(onRight ? i18n::tr("右侧") : i18n::tr("左侧"))
                .arg(archiveDeletes.size()),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes || (ctx_.isBusy && ctx_.isBusy())) return;
        if (ctx_.statusLabel) ctx_.statusLabel->setText(i18n::tr("正在后台删除压缩包条目..."));
        if (ctx_.progressBar) ctx_.progressBar->setRange(0, 0);
        auto okCount = std::make_shared<int>(0);
        QPointer<FolderActionExecutor> self(this);
        operationTaskHost_->start(
            [archiveDeletes, okCount](const std::atomic_bool& cancel,
                                      const comparetask::AsyncTaskHost::ProgressReporter&) {
                return folderarchiveops::executeDeleteBatch(archiveDeletes, cancel, okCount);
            },
            [self, okCount](const comparetask::AsyncTaskOutcome& out) {
                if (!self) return;
                if (self->ctx_.setRunning) self->ctx_.setRunning(false);
                if (self->ctx_.progressBar) self->ctx_.progressBar->setRange(0, 1000);
                if (out.canceled) {
                    if (*okCount > 0) {
                        if (self->ctx_.statusLabel)
                            self->ctx_.statusLabel->setText(i18n::tr("已取消删除压缩包条目（取消前已删除 %1 个条目），正在刷新...").arg(*okCount));
                        if (self->ctx_.requestCompare) self->ctx_.requestCompare();
                    } else if (self->ctx_.statusLabel) {
                        self->ctx_.statusLabel->setText(i18n::tr("已取消删除压缩包条目。"));
                    }
                    return;
                }
                if (!out.ok) {
                    const QString msg = (*okCount > 0)
                        ? out.error + i18n::tr("\n\n此前已成功删除 %1 个条目，已刷新视图。").arg(*okCount)
                        : out.error;
                    QMessageBox::warning(self->ctx_.hostWidget, i18n::tr("删除压缩包条目失败"), msg);
                    if (self->ctx_.statusLabel) self->ctx_.statusLabel->setText(i18n::tr("删除压缩包条目失败：") + out.error);
                    if (*okCount > 0 && self->ctx_.requestCompare) self->ctx_.requestCompare();
                    return;
                }
                if (self->ctx_.statusLabel)
                    self->ctx_.statusLabel->setText(i18n::tr("已删除 %1 个压缩包条目，正在刷新...").arg(*okCount));
                if (self->ctx_.requestCompare) self->ctx_.requestCompare();
            });
        if (ctx_.setRunning) ctx_.setRunning(true);
        return;
    }
    if (plan.operations.isEmpty()) {
        QMessageBox::information(ctx_.hostWidget,
                                 i18n::tr("没有可操作文件"),
                                 i18n::tr("所选结果在指定侧没有普通文件。"));
        return;
    }
    QStringList preview;
    const int previewCount = qMin(8, plan.operations.size());
    for (int i = 0; i < previewCount; ++i) {
        preview.append(i18n::tr("• ") + plan.operations.at(i).relativePath);
    }
    if (plan.operations.size() > previewCount) {
        preview.append(i18n::tr("• 其余 %1 个文件").arg(plan.operations.size() - previewCount));
    }
    const QString side = onRight ? i18n::tr("右侧 B") : i18n::tr("左侧 A");
    const QString boundary = type == folderoperation::DeleteFile
        ? i18n::tr("删除只尝试移入系统回收站；失败时停止，不会永久删除。")
        : i18n::tr("目标侧同名文件会先安全复制替换，确认完成后才删除源文件。");
    startOperationPlan(
        plan,
        i18n::tr("将对 %1 的 %2 个文件执行“%3”：\n%4\n\n%5\n是否继续？")
            .arg(side)
            .arg(plan.operations.size())
            .arg(folderoperation::operationName(type))
            .arg(preview.join(QLatin1Char('\n')))
            .arg(boundary),
        true,
        true);
}

void FolderActionExecutor::startOperationPlan(folderoperation::Plan plan,
                                              const QString& confirmationText,
                                              bool askConfirmation,
                                              bool prepareNewPlan,
                                              bool persistSyncState)
{
    if (ctx_.isBusy && ctx_.isBusy()) return;
    const QString path = folderoperation::journalPath(plan.leftRoot, plan.rightRoot);
    if (prepareNewPlan && QFileInfo::exists(path)) {
        QMessageBox::warning(ctx_.hostWidget,
                             i18n::tr("存在未完成任务"),
                             i18n::tr("当前文件夹仍有未完成的文件操作。请先恢复、重试或放弃该任务。"));
        updateRecoveryButtons();
        return;
    }
    QString error;
    if (prepareNewPlan && !folderoperation::preparePlan(&plan, &error)) {
        QMessageBox::warning(ctx_.hostWidget, i18n::tr("文件操作计划无效"), error);
        return;
    }
    if (askConfirmation) {
        const QMessageBox::StandardButton answer = QMessageBox::question(
            ctx_.hostWidget,
            i18n::tr("确认文件操作"),
            confirmationText,
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes || (ctx_.isBusy && ctx_.isBusy())) return;
    }
    if (!folderoperation::savePlan(path, plan, &error)) {
        QMessageBox::warning(ctx_.hostWidget, i18n::tr("无法保存恢复记录"), error);
        return;
    }

    refreshAfterOperation_ = false;
    pendingPostRefreshStatus_.clear();
    pendingSaveSyncState_ = false;
    pendingSyncLeftRoot_.clear();
    pendingSyncRightRoot_.clear();
    operationPaused_ = false;
    if (ctx_.pauseButton) ctx_.pauseButton->setText(i18n::tr("暂停操作"));
    if (ctx_.progressBar) {
        ctx_.progressBar->setRange(0, 1000);
        ctx_.progressBar->setValue(0);
    }
    if (ctx_.statusLabel) ctx_.statusLabel->setText(i18n::tr("正在准备文件操作..."));
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(
            QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
            + i18n::tr("开始文件操作计划：%1 个待处理项，恢复记录 %2。")
                  .arg(folderoperation::pendingOperationCount(plan))
                  .arg(path));
        int loggedItems = 0;
        int suppressedItems = 0;
        for (const folderoperation::Operation& operation : std::as_const(plan.operations)) {
            if (operation.state != folderoperation::Completed) {
                if (loggedItems < 50) {
                    ctx_.logView->appendPlainText(i18n::tr("  %1：%2")
                                                      .arg(folderoperation::operationName(operation.type),
                                                           operation.relativePath));
                    ++loggedItems;
                } else {
                    ++suppressedItems;
                }
            }
        }
        if (suppressedItems > 0) {
            ctx_.logView->appendPlainText(i18n::tr("  ... 其余 %1 项已省略显示").arg(suppressedItems));
        }
    }
    if (ctx_.invalidateScanCache) ctx_.invalidateScanCache();
    auto pauseGate = std::make_shared<OperationPauseGate>();
    operationPause_ = pauseGate;
    auto errorGate = std::make_shared<OperationErrorGate>();
    operationErrorGate_ = errorGate;
    const auto customErrorResolver = errorResolver_;
    auto planBox = std::make_shared<folderoperation::Plan>(plan);
    auto resultBox = std::make_shared<folderoperation::Result>();
    auto lastProgressTickMs = std::make_shared<std::atomic<qint64>>(-1);
    const QString opLeftRoot = plan.leftRoot;
    const QString opRightRoot = plan.rightRoot;
    QPointer<FolderActionExecutor> self(this);
    operationTaskHost_->start(
        [self, planBox, path, pauseGate, errorGate, customErrorResolver, resultBox, lastProgressTickMs](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            const auto isCanceled = [&canceled, pauseGate]() {
                return canceled.load(std::memory_order_acquire)
                    || pauseGate->canceled.load(std::memory_order_acquire);
            };
            const folderoperation::ErrorCallback onOpError =
                [self, errorGate, customErrorResolver, &isCanceled](
                    const folderoperation::Operation& op, int idx, const QString& err) {
                    if (isCanceled()) return folderoperation::ErrorResolution::Abort;
                    if (customErrorResolver) {
                        const auto res = customErrorResolver(op, idx, err);
                        if (self && (res == folderoperation::ErrorResolution::Skip
                                     || res == folderoperation::ErrorResolution::SkipAll)) {
                            const QString rel = op.relativePath;
                            QMetaObject::invokeMethod(
                                self,
                                [self, rel, err]() {
                                    if (self && self->ctx_.logView) {
                                        self->ctx_.logView->appendPlainText(
                                            QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                            + i18n::tr("已跳过失败项：%1（%2）").arg(rel, err));
                                    }
                                },
                                Qt::QueuedConnection);
                        }
                        return res;
                    }
                    if (!self) return folderoperation::ErrorResolution::Abort;
                    QMutexLocker locker(&errorGate->mutex);
                    if (errorGate->canceled || isCanceled()) {
                        return folderoperation::ErrorResolution::Abort;
                    }
                    errorGate->waiting = true;
                    errorGate->resolution = folderoperation::ErrorResolution::Abort;
                    locker.unlock();
                    QMetaObject::invokeMethod(
                        self,
                        [self, errorGate, op, err]() {
                            if (self) {
                                self->promptOperationError(errorGate, op, err);
                            } else {
                                errorGate->cancel();
                            }
                        },
                        Qt::QueuedConnection);
                    locker.relock();
                    while (errorGate->waiting && !errorGate->canceled && !isCanceled()) {
                        errorGate->cv.wait(&errorGate->mutex, 100);
                    }
                    return errorGate->canceled ? folderoperation::ErrorResolution::Abort : errorGate->resolution;
                };
            *resultBox = folderoperation::executePlan(
                planBox.get(),
                path,
                8ll * 1024ll * 1024ll,
                [self, pauseGate, &isCanceled]() {
                    QMutexLocker locker(&pauseGate->mutex);
                    if (!pauseGate->paused.load(std::memory_order_acquire)) {
                        return !isCanceled();
                    }
                    locker.unlock();
                    if (self) {
                        QMetaObject::invokeMethod(
                            self,
                            [self]() { if (self) self->operationPauseChanged(true); },
                            Qt::QueuedConnection);
                    }
                    locker.relock();
                    while (pauseGate->paused.load(std::memory_order_acquire) && !isCanceled()) {
                        pauseGate->cv.wait(&pauseGate->mutex);
                    }
                    const bool shouldContinue = !isCanceled();
                    locker.unlock();
                    if (self) {
                        QMetaObject::invokeMethod(
                            self,
                            [self]() { if (self) self->operationPauseChanged(false); },
                            Qt::QueuedConnection);
                    }
                    return shouldContinue;
                },
                isCanceled,
                [self, &isCanceled, lastProgressTickMs](const folderoperation::Progress& progress) {
                    if (isCanceled() || !self) return;
                    const bool isFinal = progress.operationsTotal > 0
                        && progress.operationsCompleted >= progress.operationsTotal;
                    if (!comparetask::AsyncTaskHost::shouldEmitProgress(*lastProgressTickMs, isFinal)) {
                        return;
                    }
                    QMetaObject::invokeMethod(
                        self,
                        [self, progress]() {
                            if (self && self->operationTaskHost_ && self->operationTaskHost_->isRunning()) {
                                self->updateOperationProgress(progress.operationsTotal,
                                                              progress.operationsCompleted,
                                                              progress.bytesTotal,
                                                              progress.bytesCompleted,
                                                              progress.currentPath,
                                                              progress.currentAction);
                            }
                        },
                        Qt::QueuedConnection);
                },
                folderoperation::DeleteCallback(),
                onOpError);
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || isCanceled();
            out.error = resultBox->error;
            return out;
        },
        [self, resultBox, persistSyncState, opLeftRoot, opRightRoot](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            self->operationPause_.reset();
            self->operationErrorGate_.reset();
            self->operationPaused_ = false;
            if (self->ctx_.pauseButton) self->ctx_.pauseButton->setText(i18n::tr("暂停操作"));
            if (out.canceled || resultBox->canceled) {
                self->operationsCanceled();
            } else if (!out.ok || !resultBox->ok) {
                self->operationsFailed(out.error);
            } else {
                if (persistSyncState && resultBox->skippedCount == 0) {
                    self->pendingSaveSyncState_ = true;
                    self->pendingSyncLeftRoot_ = opLeftRoot;
                    self->pendingSyncRightRoot_ = opRightRoot;
                }
                self->operationsCompleted(resultBox->skippedCount);
            }
            if (self->ctx_.setRunning) self->ctx_.setRunning(false);
            self->updateRecoveryButtons();
            if (self->refreshAfterOperation_) {
                self->refreshAfterOperation_ = false;
                if (self->ctx_.requestCompare) self->ctx_.requestCompare();
            }
        });
    if (ctx_.setRunning) ctx_.setRunning(true);
}

void FolderActionExecutor::promptOperationError(const std::shared_ptr<OperationErrorGate>& gate,
                                                const folderoperation::Operation& op,
                                                const QString& error)
{
    if (!gate) return;
    auto* box = new QMessageBox(ctx_.hostWidget);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setIcon(QMessageBox::Warning);
    box->setWindowTitle(i18n::tr("文件操作遇到问题"));
    box->setText(i18n::tr("执行“%1”时无法处理文件：%2\n\n原因：%3\n\n请选择处理方式：")
                     .arg(folderoperation::operationName(op.type), op.relativePath, error));
    QPushButton* retryBtn = box->addButton(i18n::tr("重试"), QMessageBox::AcceptRole);
    QPushButton* skipBtn = box->addButton(i18n::tr("跳过"), QMessageBox::ActionRole);
    QPushButton* skipAllBtn = box->addButton(i18n::tr("全部跳过"), QMessageBox::ActionRole);
    QPushButton* abortBtn = box->addButton(i18n::tr("取消"), QMessageBox::RejectRole);
    box->setDefaultButton(retryBtn);
    {
        QMutexLocker locker(&gate->mutex);
        if (gate->canceled) {
            box->deleteLater();
            return;
        }
        gate->activeDialog = box;
    }
    const QString relPath = op.relativePath;
    connect(box, &QDialog::finished, this, [this, gate, box, retryBtn, skipBtn, skipAllBtn, abortBtn, relPath, error](int) {
        QAbstractButton* clicked = box->clickedButton();
        folderoperation::ErrorResolution res = folderoperation::ErrorResolution::Abort;
        if (clicked == retryBtn) res = folderoperation::ErrorResolution::Retry;
        else if (clicked == skipBtn) res = folderoperation::ErrorResolution::Skip;
        else if (clicked == skipAllBtn) res = folderoperation::ErrorResolution::SkipAll;
        else if (clicked == abortBtn || !clicked) res = folderoperation::ErrorResolution::Abort;

        if (ctx_.logView) {
            const QString stamp = QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "));
            if (res == folderoperation::ErrorResolution::Retry) {
                ctx_.logView->appendPlainText(stamp + i18n::tr("正在重试：%1").arg(relPath));
            } else if (res == folderoperation::ErrorResolution::Skip) {
                ctx_.logView->appendPlainText(stamp + i18n::tr("已跳过失败项：%1（%2）").arg(relPath, error));
            } else if (res == folderoperation::ErrorResolution::SkipAll) {
                ctx_.logView->appendPlainText(stamp + i18n::tr("已选择全部跳过后续失败项，当前跳过：%1（%2）").arg(relPath, error));
            }
        }
        QMutexLocker locker(&gate->mutex);
        gate->activeDialog.clear();
        gate->resolution = res;
        gate->waiting = false;
        gate->cv.wakeAll();
    });
    box->open();
}

void FolderActionExecutor::togglePause()
{
    if (!operationTaskHost_ || !operationTaskHost_->isRunning() || !operationPause_) return;
    if (operationPaused_) {
        operationPause_->resume();
        if (ctx_.pauseButton) ctx_.pauseButton->setEnabled(false);
        if (ctx_.statusLabel) ctx_.statusLabel->setText(i18n::tr("正在继续文件操作..."));
    } else {
        operationPause_->requestPause();
        if (ctx_.pauseButton) ctx_.pauseButton->setEnabled(false);
        if (ctx_.statusLabel) ctx_.statusLabel->setText(i18n::tr("将在当前文件提交后暂停..."));
    }
}

void FolderActionExecutor::operationPauseChanged(bool paused)
{
    operationPaused_ = paused;
    if (ctx_.pauseButton) {
        ctx_.pauseButton->setText(paused ? i18n::tr("继续操作") : i18n::tr("暂停操作"));
        ctx_.pauseButton->setEnabled(operationTaskHost_ && operationTaskHost_->isRunning());
    }
    if (ctx_.statusLabel) {
        ctx_.statusLabel->setText(paused ? i18n::tr("文件操作已在文件边界暂停。") : i18n::tr("文件操作已继续。"));
    }
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                      + (paused ? i18n::tr("文件操作已暂停。") : i18n::tr("文件操作已继续。")));
    }
}

void FolderActionExecutor::updateOperationProgress(quint64 operationsTotal,
                                                   quint64 operationsCompleted,
                                                   quint64 bytesTotal,
                                                   quint64 bytesCompleted,
                                                   const QString& currentPath,
                                                   const QString& currentAction)
{
    const quint64 value = bytesTotal == 0
        ? (operationsTotal == 0 ? 0 : operationsCompleted * 1000 / operationsTotal)
        : qMin<quint64>(1000, bytesCompleted * 1000 / bytesTotal);
    if (ctx_.progressBar) ctx_.progressBar->setValue(static_cast<int>(value));
    if (ctx_.statusLabel) {
        ctx_.statusLabel->setText(i18n::tr("正在%1：%2；已完成 %3 / %4 项，%5 / %6")
                                      .arg(currentAction,
                                           currentPath,
                                           QString::number(operationsCompleted),
                                           QString::number(operationsTotal),
                                           formatutils::formatBytes(static_cast<qint64>(bytesCompleted), formatutils::ByteUnitStyle::Short),
                                           formatutils::formatBytes(static_cast<qint64>(bytesTotal), formatutils::ByteUnitStyle::Short)));
    }
}

void FolderActionExecutor::operationsCompleted(int skippedCount)
{
    refreshAfterOperation_ = true;
    if (skippedCount > 0) {
        const QString msg = i18n::tr("文件操作已完成（已跳过 %1 个失败项），正在刷新比较结果...").arg(skippedCount);
        pendingPostRefreshStatus_ = i18n::tr("文件操作已完成，共跳过 %1 个失败项（详情见操作日志）。").arg(skippedCount);
        if (ctx_.statusLabel) ctx_.statusLabel->setText(msg);
        if (ctx_.logView) {
            ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                          + i18n::tr("文件操作计划完成，跳过 %1 个失败项，恢复记录已清除。").arg(skippedCount));
        }
        return;
    }
    if (ctx_.statusLabel) ctx_.statusLabel->setText(i18n::tr("文件操作完成，正在刷新比较结果..."));
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                      + i18n::tr("文件操作计划全部完成，恢复记录已清除。"));
    }
}

void FolderActionExecutor::operationsCanceled()
{
    refreshAfterOperation_ = true;
    const QString msg = i18n::tr("文件操作已取消；已提交项保留，未完成项可恢复。");
    pendingPostRefreshStatus_ = msg;
    if (ctx_.statusLabel) ctx_.statusLabel->setText(msg);
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                      + i18n::tr("文件操作已取消，恢复记录已保留。"));
    }
}

void FolderActionExecutor::operationsFailed(const QString& error)
{
    refreshAfterOperation_ = true;
    const QString msg = i18n::tr("文件操作失败：") + error + i18n::tr("；失败项可重试。");
    pendingPostRefreshStatus_ = msg;
    if (ctx_.statusLabel) ctx_.statusLabel->setText(msg);
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                      + i18n::tr("文件操作失败：") + error);
    }
}

void FolderActionExecutor::resumeOperations()
{
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    if ((ctx_.isBusy && ctx_.isBusy()) || roots.first.isEmpty() || roots.second.isEmpty()) return;
    folderoperation::Plan plan;
    QString error;
    const QString path = folderoperation::journalPath(roots.first, roots.second);
    if (!folderoperation::loadPlan(path, &plan, &error)) {
        QMessageBox::warning(ctx_.hostWidget, i18n::tr("无法恢复文件操作"), error);
        updateRecoveryButtons();
        return;
    }
    startOperationPlan(plan, QString(), false, false);
}

void FolderActionExecutor::retryOperations()
{
    resumeOperations();
}

void FolderActionExecutor::discardOperationRecovery()
{
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    if ((ctx_.isBusy && ctx_.isBusy()) || roots.first.isEmpty() || roots.second.isEmpty()) return;
    const QMessageBox::StandardButton answer = QMessageBox::question(
        ctx_.hostWidget,
        i18n::tr("放弃恢复"),
        i18n::tr("只会删除未完成任务的恢复记录，不会回滚或删除已提交文件。是否继续？"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer != QMessageBox::Yes) return;
    QString error;
    if (!folderoperation::discardPlan(folderoperation::journalPath(roots.first, roots.second), &error)) {
        QMessageBox::warning(ctx_.hostWidget, i18n::tr("无法放弃恢复"), error);
        return;
    }
    if (ctx_.statusLabel) ctx_.statusLabel->setText(i18n::tr("已放弃未完成任务的恢复记录；已提交文件保持不变。"));
    if (ctx_.logView) {
        ctx_.logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss "))
                                      + i18n::tr("已放弃文件操作恢复记录。"));
    }
    updateRecoveryButtons();
}

void FolderActionExecutor::updateRecoveryButtons()
{
    const auto roots = ctx_.getRoots ? ctx_.getRoots() : QPair<QString, QString>{};
    const bool busyNow = ctx_.isBusy && ctx_.isBusy();
    const bool available = !busyNow
        && !roots.first.isEmpty() && !roots.second.isEmpty()
        && QFileInfo::exists(folderoperation::journalPath(roots.first, roots.second));
    bool hasFailure = false;
    if (available) {
        folderoperation::Plan plan;
        QString error;
        if (folderoperation::loadPlan(folderoperation::journalPath(roots.first, roots.second),
                                      &plan, &error)) {
            for (const folderoperation::Operation& operation : std::as_const(plan.operations)) {
                hasFailure = hasFailure || operation.state == folderoperation::Failed;
            }
        }
    }
    if (ctx_.resumeButton) ctx_.resumeButton->setEnabled(available);
    if (ctx_.retryButton) ctx_.retryButton->setEnabled(available && hasFailure);
    if (ctx_.discardButton) ctx_.discardButton->setEnabled(available);
}

