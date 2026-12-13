#ifndef BFC_FOLDERCOMPARER_INTERNAL_H
#define BFC_FOLDERCOMPARER_INTERNAL_H

#include "foldercomparer.h"

#include <QMap>
#include <QString>

namespace foldercompare {
namespace detail {

struct FilePair {
    FilePair()
        : hasLeft(false),
          hasRight(false),
          isDirectory(false),
          leftVirtual(false),
          rightVirtual(false),
          hasLeftCrc(false),
          hasRightCrc(false),
          leftSize(-1),
          rightSize(-1),
          leftModifiedMs(-1),
          rightModifiedMs(-1),
          leftCrc32(0),
          rightCrc32(0)
    {
    }

    bool hasLeft;
    bool hasRight;
    bool isDirectory;
    bool leftVirtual;
    bool rightVirtual;
    bool hasLeftCrc;
    bool hasRightCrc;
    QString relativePath;
    QString leftPath;
    QString rightPath;
    qint64 leftSize;
    qint64 rightSize;
    qint64 leftModifiedMs;
    qint64 rightModifiedMs;
    quint32 leftCrc32;
    quint32 rightCrc32;
};

bool isSafeRelativePath(const QString& rel);
bool shouldInclude(const FolderCompareOptions& options, const QString& relativePath);
bool addSnapshotEntries(const QString& snapshotPath,
                        bool left,
                        const FolderCompareOptions& options,
                        QMap<QString, FilePair>* pairs,
                        FolderCompareResult* result,
                        CancelCallback shouldCancel,
                        ProgressCallback onProgress);

} // namespace detail
} // namespace foldercompare

#endif // BFC_FOLDERCOMPARER_INTERNAL_H
