#ifndef BFC_FOLDERCOMPARER_INTERNAL_H
#define BFC_FOLDERCOMPARER_INTERNAL_H

#include "foldercomparer.h"

#include <QMap>
#include <QString>
#include <QVector>

#include <atomic>
#include <mutex>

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
          leftReadError(false),
          rightReadError(false),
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
    bool leftReadError;
    bool rightReadError;
    bool alignedOverride = false;
    QString leftReadErrorDetail;
    QString rightReadErrorDetail;
    QString relativePath;
    QString rightRelativePath;
    QString leftPath;
    QString rightPath;
    qint64 leftSize;
    qint64 rightSize;
    qint64 leftModifiedMs;
    qint64 rightModifiedMs;
    quint32 leftCrc32;
    quint32 rightCrc32;
};

struct ScannedItem {
    QString key;
    QString relativePath;
    QString path;
    qint64 size = -1;
    qint64 modifiedMs = -1;
    quint32 crc32 = 0;
    bool hasCrc = false;
    bool isDirectory = false;
    bool isVirtual = false;
    bool readError = false;
    QString readErrorDetail;
};

bool isSafeRelativePath(const QString& rel);
bool shouldInclude(const FolderCompareOptions& options, const QString& relativePath);
bool enumerateSideParallel(const QString& rootPath,
                           const FolderCompareOptions& options,
                           int workerCount,
                           QVector<ScannedItem>* outItems,
                           std::atomic<quint64>* discoveredCount,
                           std::mutex* progressMutex,
                           FolderProgress* sharedProgress,
                           CancelCallback shouldCancel,
                           ProgressCallback onProgress,
                           bool* canceledOut);
void mergeScannedItems(const QVector<ScannedItem>& items,
                       bool left,
                       QMap<QString, FilePair>* pairs);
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
