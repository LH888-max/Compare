#include "archivewriteactions.h"

#include "archivewriter.h"
#include "asynctaskhost.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAction>
#include <QFileInfo>
#include <QMessageBox>
#include <QPointer>
#include <memory>

namespace archivewriteactions {

namespace {

bool isWritableArchive(const QString& path)
{
    return archivewriter::isWritableArchivePath(path) && QFileInfo::exists(path);
}

QString normalizeSubdirPrefix(const QString& entryPath, bool isDir)
{
    if (entryPath.isEmpty()) {
        return QString();
    }
    QString p = entryPath;
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (isDir) {
        if (!p.endsWith(QLatin1Char('/'))) {
            p.append(QLatin1Char('/'));
        }
        return p;
    }
    const int slash = p.lastIndexOf(QLatin1Char('/'));
    return (slash >= 0) ? p.left(slash + 1) : QString();
}

void runArchiveWriteAsync(QWidget* parent,
                          const QString& failureTitle,
                          const QString& busyMessage,
                          const std::function<bool(QString* err)>& work,
                          const std::function<void()>& onModified,
                          const std::function<void(bool, const QString&)>& onBusyChanged)
{
    if (!parent) return;
    auto* host = parent->findChild<comparetask::AsyncTaskHost*>(
        QStringLiteral("archiveWriteTaskHost"), Qt::FindDirectChildrenOnly);
    if (!host) {
        host = new comparetask::AsyncTaskHost(parent);
        host->setObjectName(QStringLiteral("archiveWriteTaskHost"));
    }
    if (host->isRunning()) {
        QMessageBox::information(parent, failureTitle,
                                 i18n::tr("正在执行另一项压缩包写入任务，请稍候完成。"));
        return;
    }
    auto errBox = std::make_shared<QString>();
    const QPointer<QWidget> parentPtr(parent);
    if (onBusyChanged) onBusyChanged(true, busyMessage);
    host->start(
        [work, errBox](const std::atomic_bool& canceled,
                       const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            if (canceled.load(std::memory_order_acquire)) { out.canceled = true; return out; }
            out.ok = work(errBox.get());
            out.error = *errBox;
            return out;
        },
        [parentPtr, failureTitle, onModified, onBusyChanged](const comparetask::AsyncTaskOutcome& out) {
            if (!parentPtr) return;
            if (onBusyChanged) onBusyChanged(false, QString());
            if (out.canceled) return;
            if (!out.ok) {
                QMessageBox::warning(parentPtr, failureTitle, out.error);
                return;
            }
            if (onModified) onModified();
        });
}

} // namespace

void populateContextMenu(QMenu& menu,
                         QWidget* parent,
                         const TargetContext& ctx,
                         const std::function<void()>& onModified,
                         const std::function<void(bool, const QString&)>& onBusyChanged)
{
    const bool leftWritable = isWritableArchive(ctx.leftArchivePath);
    const bool rightWritable = isWritableArchive(ctx.rightArchivePath);
    if (!leftWritable && !rightWritable) {
        return;
    }

    menu.addSeparator();

    if (!ctx.isDirectory && ctx.hasLeft && leftWritable && rightWritable) {
        QAction* copyL2R = menu.addAction(i18n::tr("复制到右侧压缩包"));
        QObject::connect(copyL2R, &QAction::triggered, parent, [parent, ctx, onModified, onBusyChanged]() {
            runArchiveWriteAsync(
                parent, i18n::tr("写入压缩包失败"),
                i18n::tr("正在将条目写入右侧压缩包..."),
                [ctx](QString* err) {
                    return archivewriter::copyEntryBetweenArchives(
                        ctx.leftArchivePath, ctx.entryPath, ctx.rightArchivePath, ctx.entryPath, err);
                },
                onModified, onBusyChanged);
        });
    }

    if (!ctx.isDirectory && ctx.hasRight && leftWritable && rightWritable) {
        QAction* copyR2L = menu.addAction(i18n::tr("复制到左侧压缩包"));
        QObject::connect(copyR2L, &QAction::triggered, parent, [parent, ctx, onModified, onBusyChanged]() {
            runArchiveWriteAsync(
                parent, i18n::tr("写入压缩包失败"),
                i18n::tr("正在将条目写入左侧压缩包..."),
                [ctx](QString* err) {
                    return archivewriter::copyEntryBetweenArchives(
                        ctx.rightArchivePath, ctx.entryPath, ctx.leftArchivePath, ctx.entryPath, err);
                },
                onModified, onBusyChanged);
        });
    }

    if (ctx.hasLeft && leftWritable) {
        QAction* delLeft = menu.addAction(
            ctx.isDirectory ? i18n::tr("从左侧压缩包删除目录...")
                            : i18n::tr("从左侧压缩包删除条目..."));
        QObject::connect(delLeft, &QAction::triggered, parent, [parent, ctx, onModified, onBusyChanged]() {
            const auto btn = QMessageBox::question(
                parent,
                i18n::tr("确认删除压缩包条目"),
                i18n::tr("确定从左侧压缩包中永久删除“%1”吗？").arg(ctx.entryPath),
                QMessageBox::Yes | QMessageBox::No,
                QMessageBox::No);
            if (btn != QMessageBox::Yes) return;
            runArchiveWriteAsync(
                parent, i18n::tr("删除压缩包条目失败"),
                i18n::tr("正在从左侧压缩包删除条目..."),
                [ctx](QString* err) {
                    return archivewriter::deleteEntryFromArchive(
                        ctx.leftArchivePath, ctx.entryPath, ctx.isDirectory, err);
                },
                onModified, onBusyChanged);
        });
    }

    if (ctx.hasRight && rightWritable) {
        QAction* delRight = menu.addAction(
            ctx.isDirectory ? i18n::tr("从右侧压缩包删除目录...")
                            : i18n::tr("从右侧压缩包删除条目..."));
        QObject::connect(delRight, &QAction::triggered, parent, [parent, ctx, onModified, onBusyChanged]() {
            const auto btn = QMessageBox::question(
                parent,
                i18n::tr("确认删除压缩包条目"),
                i18n::tr("确定从右侧压缩包中永久删除“%1”吗？").arg(ctx.entryPath),
                QMessageBox::Yes | QMessageBox::No,
                QMessageBox::No);
            if (btn != QMessageBox::Yes) return;
            runArchiveWriteAsync(
                parent, i18n::tr("删除压缩包条目失败"),
                i18n::tr("正在从右侧压缩包删除条目..."),
                [ctx](QString* err) {
                    return archivewriter::deleteEntryFromArchive(
                        ctx.rightArchivePath, ctx.entryPath, ctx.isDirectory, err);
                },
                onModified, onBusyChanged);
        });
    }

    if (leftWritable) {
        QAction* addLeft = menu.addAction(i18n::tr("向左侧压缩包添加本地文件..."));
        QObject::connect(addLeft, &QAction::triggered, parent, [parent, ctx, onModified, onBusyChanged]() {
            const QString localFile = workflowux::browseOpenFile(
                parent, i18n::tr("选择要添加到左侧压缩包的本地文件"),
                ctx.leftArchivePath, ctx.rightArchivePath, QStringLiteral("archive"));
            if (localFile.isEmpty()) return;
            const QString targetPath =
                normalizeSubdirPrefix(ctx.entryPath, ctx.isDirectory) + QFileInfo(localFile).fileName();
            runArchiveWriteAsync(
                parent, i18n::tr("添加文件到压缩包失败"),
                i18n::tr("正在向左侧压缩包添加本地文件..."),
                [ctx, localFile, targetPath](QString* err) {
                    return archivewriter::addLocalFileToArchive(
                        ctx.leftArchivePath, localFile, targetPath, err);
                },
                onModified, onBusyChanged);
        });
    }

    if (rightWritable) {
        QAction* addRight = menu.addAction(i18n::tr("向右侧压缩包添加本地文件..."));
        QObject::connect(addRight, &QAction::triggered, parent, [parent, ctx, onModified, onBusyChanged]() {
            const QString localFile = workflowux::browseOpenFile(
                parent, i18n::tr("选择要添加到右侧压缩包的本地文件"),
                ctx.rightArchivePath, ctx.leftArchivePath, QStringLiteral("archive"));
            if (localFile.isEmpty()) return;
            const QString targetPath =
                normalizeSubdirPrefix(ctx.entryPath, ctx.isDirectory) + QFileInfo(localFile).fileName();
            runArchiveWriteAsync(
                parent, i18n::tr("添加文件到压缩包失败"),
                i18n::tr("正在向右侧压缩包添加本地文件..."),
                [ctx, localFile, targetPath](QString* err) {
                    return archivewriter::addLocalFileToArchive(
                        ctx.rightArchivePath, localFile, targetPath, err);
                },
                onModified, onBusyChanged);
        });
    }
}

} // namespace archivewriteactions
