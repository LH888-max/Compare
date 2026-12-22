#ifndef BFC_FOLDERARCHIVEOPS_H
#define BFC_FOLDERARCHIVEOPS_H

#include "asynctaskhost.h"

#include <QPair>
#include <QString>
#include <QVector>

#include <atomic>
#include <memory>

namespace folderarchiveops {

struct VirtualArchiveCopyOp {
    bool srcIsArchive = false;
    bool dstIsArchive = false;
    QString srcPath;
    QString srcInner;
    QString dstPath;
    QString dstInner;
    QString relPath;
};

bool splitVirtualArchivePath(const QString& path, QString* archOut, QString* innerOut);
bool resolveTargetArchiveInRoot(const QString& rootDir,
                                const QString& relativePath,
                                QString* archOut,
                                QString* innerOut);

comparetask::AsyncTaskOutcome executeCopyBatch(
    const QVector<VirtualArchiveCopyOp>& archiveOps,
    const std::atomic_bool& cancel,
    const std::shared_ptr<QString>& errBox,
    const std::shared_ptr<int>& okCount);

comparetask::AsyncTaskOutcome executeDeleteBatch(
    const QVector<QPair<QString, QString>>& archiveDeletes,
    const std::atomic_bool& cancel,
    const std::shared_ptr<int>& okCount);

} // namespace folderarchiveops

#endif // BFC_FOLDERARCHIVEOPS_H
