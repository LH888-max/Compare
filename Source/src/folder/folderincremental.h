#ifndef FOLDERINCREMENTAL_H
#define FOLDERINCREMENTAL_H

#include "foldercomparer.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace foldercompare {

struct IncrementalRefreshRequest {
    QStringList relativeFilePaths;
    QStringList relativeDirPrefixes;
};

struct IncrementalRefreshResult {
    bool ok = false;
    bool canceled = false;
    QString error;
    int refreshedItems = 0;
    int addedItems = 0;
    int removedItems = 0;
    QVector<FolderEntry> mergedEntries;
};

IncrementalRefreshResult refreshFolderSubset(const QString& leftRoot,
                                             const QString& rightRoot,
                                             const QVector<FolderEntry>& existingEntries,
                                             const IncrementalRefreshRequest& request,
                                             const FolderCompareOptions& options = FolderCompareOptions(),
                                             CancelCallback shouldCancel = CancelCallback());

} // namespace foldercompare

#endif // FOLDERINCREMENTAL_H
