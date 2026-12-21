#include "archivewriteactions.h"

#include "archivewriter.h"

#include <QAction>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>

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

} // namespace

void populateContextMenu(QMenu& menu,
                         QWidget* parent,
                         const TargetContext& ctx,
                         const std::function<void()>& onModified)
{
    const bool leftWritable = isWritableArchive(ctx.leftArchivePath);
    const bool rightWritable = isWritableArchive(ctx.rightArchivePath);
    if (!leftWritable && !rightWritable) {
        return;
    }

    menu.addSeparator();

    if (!ctx.isDirectory && ctx.hasLeft && leftWritable && rightWritable) {
        QAction* copyL2R = menu.addAction(QStringLiteral("复制到右侧压缩包"));
        QObject::connect(copyL2R, &QAction::triggered, parent, [parent, ctx, onModified]() {
            QString err;
            if (!archivewriter::copyEntryBetweenArchives(
                    ctx.leftArchivePath, ctx.entryPath, ctx.rightArchivePath, ctx.entryPath, &err)) {
                QMessageBox::warning(parent, QStringLiteral("写入压缩包失败"), err);
                return;
            }
            if (onModified) onModified();
        });
    }

    if (!ctx.isDirectory && ctx.hasRight && leftWritable && rightWritable) {
        QAction* copyR2L = menu.addAction(QStringLiteral("复制到左侧压缩包"));
        QObject::connect(copyR2L, &QAction::triggered, parent, [parent, ctx, onModified]() {
            QString err;
            if (!archivewriter::copyEntryBetweenArchives(
                    ctx.rightArchivePath, ctx.entryPath, ctx.leftArchivePath, ctx.entryPath, &err)) {
                QMessageBox::warning(parent, QStringLiteral("写入压缩包失败"), err);
                return;
            }
            if (onModified) onModified();
        });
    }

    if (ctx.hasLeft && leftWritable) {
        QAction* delLeft = menu.addAction(
            ctx.isDirectory ? QStringLiteral("从左侧压缩包删除目录...")
                            : QStringLiteral("从左侧压缩包删除条目..."));
        QObject::connect(delLeft, &QAction::triggered, parent, [parent, ctx, onModified]() {
            const auto btn = QMessageBox::question(
                parent,
                QStringLiteral("确认删除压缩包条目"),
                QStringLiteral("确定从左侧压缩包中永久删除“%1”吗？").arg(ctx.entryPath),
                QMessageBox::Yes | QMessageBox::No,
                QMessageBox::No);
            if (btn != QMessageBox::Yes) return;
            QString err;
            if (!archivewriter::deleteEntryFromArchive(
                    ctx.leftArchivePath, ctx.entryPath, ctx.isDirectory, &err)) {
                QMessageBox::warning(parent, QStringLiteral("删除压缩包条目失败"), err);
                return;
            }
            if (onModified) onModified();
        });
    }

    if (ctx.hasRight && rightWritable) {
        QAction* delRight = menu.addAction(
            ctx.isDirectory ? QStringLiteral("从右侧压缩包删除目录...")
                            : QStringLiteral("从右侧压缩包删除条目..."));
        QObject::connect(delRight, &QAction::triggered, parent, [parent, ctx, onModified]() {
            const auto btn = QMessageBox::question(
                parent,
                QStringLiteral("确认删除压缩包条目"),
                QStringLiteral("确定从右侧压缩包中永久删除“%1”吗？").arg(ctx.entryPath),
                QMessageBox::Yes | QMessageBox::No,
                QMessageBox::No);
            if (btn != QMessageBox::Yes) return;
            QString err;
            if (!archivewriter::deleteEntryFromArchive(
                    ctx.rightArchivePath, ctx.entryPath, ctx.isDirectory, &err)) {
                QMessageBox::warning(parent, QStringLiteral("删除压缩包条目失败"), err);
                return;
            }
            if (onModified) onModified();
        });
    }

    if (leftWritable) {
        QAction* addLeft = menu.addAction(QStringLiteral("向左侧压缩包添加本地文件..."));
        QObject::connect(addLeft, &QAction::triggered, parent, [parent, ctx, onModified]() {
            const QString localFile = QFileDialog::getOpenFileName(
                parent, QStringLiteral("选择要添加到左侧压缩包的本地文件"));
            if (localFile.isEmpty()) return;
            const QString targetPath =
                normalizeSubdirPrefix(ctx.entryPath, ctx.isDirectory) + QFileInfo(localFile).fileName();
            QString err;
            if (!archivewriter::addLocalFileToArchive(ctx.leftArchivePath, localFile, targetPath, &err)) {
                QMessageBox::warning(parent, QStringLiteral("添加文件到压缩包失败"), err);
                return;
            }
            if (onModified) onModified();
        });
    }

    if (rightWritable) {
        QAction* addRight = menu.addAction(QStringLiteral("向右侧压缩包添加本地文件..."));
        QObject::connect(addRight, &QAction::triggered, parent, [parent, ctx, onModified]() {
            const QString localFile = QFileDialog::getOpenFileName(
                parent, QStringLiteral("选择要添加到右侧压缩包的本地文件"));
            if (localFile.isEmpty()) return;
            const QString targetPath =
                normalizeSubdirPrefix(ctx.entryPath, ctx.isDirectory) + QFileInfo(localFile).fileName();
            QString err;
            if (!archivewriter::addLocalFileToArchive(ctx.rightArchivePath, localFile, targetPath, &err)) {
                QMessageBox::warning(parent, QStringLiteral("添加文件到压缩包失败"), err);
                return;
            }
            if (onModified) onModified();
        });
    }
}

} // namespace archivewriteactions
