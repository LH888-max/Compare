#include "folderarchiveops.h"

#include "archivecomparer.h"
#include "archivewriter.h"
#include "folderresultmodel.h"
#include "i18n.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QStringList>
#include <QTemporaryDir>


namespace folderarchiveops {

bool splitVirtualArchivePath(const QString& path, QString* archOut, QString* innerOut)
{
    int bang = path.indexOf(QLatin1Char('!'));
    while (bang > 0 && bang + 1 < path.size()) {
        const QString candidate = path.left(bang);
        if (QFileInfo(candidate).isFile() && archivewriter::isWritableArchivePath(candidate)) {
            if (archOut) *archOut = candidate;
            if (innerOut) *innerOut = path.mid(bang + 1);
            return true;
        }
        bang = path.indexOf(QLatin1Char('!'), bang + 1);
    }
    return false;
}

bool resolveTargetArchiveInRoot(const QString& rootDir,
                                const QString& relativePath,
                                QString* archOut,
                                QString* innerOut)
{
    const QString norm = QDir::fromNativeSeparators(relativePath);
    int slash = norm.indexOf(QLatin1Char('/'));
    while (slash > 0) {
        const QString prefix = norm.left(slash);
        const QString candidate = QDir(rootDir).filePath(prefix);
        if (QFileInfo(candidate).isFile() && archivewriter::isWritableArchivePath(candidate)) {
            if (archOut) *archOut = candidate;
            if (innerOut) *innerOut = norm.mid(slash + 1);
            return true;
        }
        slash = norm.indexOf(QLatin1Char('/'), slash + 1);
    }
    return false;
}

comparetask::AsyncTaskOutcome executeCopyBatch(
    const QVector<VirtualArchiveCopyOp>& archiveOps,
    const std::atomic_bool& cancel,
    const std::shared_ptr<QString>& errBox,
    const std::shared_ptr<int>& okCount)
{
    comparetask::AsyncTaskOutcome out;
    QHash<QString, QVector<VirtualArchiveCopyOp>> byDestArchive;
    QStringList destOrder;
    QVector<VirtualArchiveCopyOp> extractOnly;
    for (const VirtualArchiveCopyOp& op : archiveOps) {
        if (op.dstIsArchive) {
            QString key = QFileInfo(op.dstPath).absoluteFilePath();
#ifdef Q_OS_WIN
            key = key.toLower();
#endif
            if (!byDestArchive.contains(key)) destOrder.append(key);
            byDestArchive[key].append(op);
        } else if (op.srcIsArchive) {
            extractOnly.append(op);
        }
    }
    for (const VirtualArchiveCopyOp& op : std::as_const(extractOnly)) {
        if (cancel.load(std::memory_order_acquire)) { out.canceled = true; return out; }
        QString err;
        QDir().mkpath(QFileInfo(op.dstPath).absolutePath());
        if (!archivecompare::extractEntry(
                op.srcPath, op.srcInner, op.dstPath, 512ull * 1024ull * 1024ull, &err)) {
            *errBox = err.isEmpty() ? i18n::tr("写入压缩包条目失败：") + op.relPath : err;
            out.ok = false; out.error = *errBox; return out;
        }
        ++(*okCount);
    }
    for (const QString& key : std::as_const(destOrder)) {
        if (cancel.load(std::memory_order_acquire)) { out.canceled = true; return out; }
        const QVector<VirtualArchiveCopyOp>& group = byDestArchive.value(key);
        const QString dstPath = group.first().dstPath;
        QTemporaryDir tempDir;
        QVector<archivewriter::WriteOperation> batchOps;
        batchOps.reserve(group.size());
        int tempIdx = 0;
        for (const VirtualArchiveCopyOp& op : std::as_const(group)) {
            if (cancel.load(std::memory_order_acquire)) { out.canceled = true; return out; }
            archivewriter::WriteOperation wop;
            wop.kind = archivewriter::WriteOperation::PutFile;
            wop.entryPath = op.dstInner;
            if (op.srcIsArchive) {
                if (!tempDir.isValid()) {
                    *errBox = i18n::tr("无法创建临时解压目录。");
                    out.ok = false; out.error = *errBox; return out;
                }
                const QString extracted = tempDir.filePath(QStringLiteral("entry_%1.bin").arg(tempIdx++));
                QString err;
                if (!archivecompare::extractEntry(
                        op.srcPath, op.srcInner, extracted, 512ull * 1024ull * 1024ull, &err)) {
                    *errBox = err.isEmpty() ? i18n::tr("写入压缩包条目失败：") + op.relPath : err;
                    out.ok = false; out.error = *errBox; return out;
                }
                wop.localSourcePath = extracted;
            } else {
                wop.localSourcePath = op.srcPath;
            }
            batchOps.append(wop);
        }
        QString err;
        if (!archivewriter::modifyArchive(dstPath, batchOps, &err)) {
            *errBox = err.isEmpty() ? i18n::tr("写入压缩包条目失败：") + dstPath : err;
            out.ok = false; out.error = *errBox; return out;
        }
        *okCount += group.size();
    }
    out.ok = true;
    return out;
}

comparetask::AsyncTaskOutcome executeDeleteBatch(
    const QVector<QPair<QString, QString>>& archiveDeletes,
    const std::atomic_bool& cancel,
    const std::shared_ptr<int>& okCount)
{
    comparetask::AsyncTaskOutcome out;
    QHash<QString, QPair<QString, QVector<archivewriter::WriteOperation>>> byArchive;
    QStringList order;
    for (const auto& pair : archiveDeletes) {
        QString key = QFileInfo(pair.first).absoluteFilePath();
#ifdef Q_OS_WIN
        key = key.toLower();
#endif
        if (!byArchive.contains(key)) {
            order.append(key);
            byArchive.insert(key, {pair.first, {}});
        }
        archivewriter::WriteOperation wop;
        wop.kind = archivewriter::WriteOperation::DeletePath;
        wop.entryPath = pair.second;
        wop.deleteDirectoryPrefix = false;
        byArchive[key].second.append(wop);
    }
    for (const QString& key : std::as_const(order)) {
        if (cancel.load(std::memory_order_acquire)) { out.canceled = true; return out; }
        const auto& entry = byArchive.value(key);
        QString err;
        if (!archivewriter::modifyArchive(entry.first, entry.second, &err)) {
            out.ok = false; out.error = err; return out;
        }
        *okCount += entry.second.size();
    }
    out.ok = true;
    return out;
}

} // namespace folderarchiveops
