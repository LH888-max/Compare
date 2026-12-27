#ifndef BFC_FOLDERCOMPARER_INTERNAL_H
#define BFC_FOLDERCOMPARER_INTERNAL_H

#include "foldercomparer.h"

#include <QHash>
#include <QString>
#include <QVector>

#include <atomic>
#include <mutex>

namespace foldercompare {
namespace detail {

enum PairFlag : quint8 {
    PairHasLeft = 1u << 0,
    PairHasRight = 1u << 1,
    PairLeftVirtual = 1u << 2,
    PairRightVirtual = 1u << 3,
    PairAlignedOverride = 1u << 4,
    PairHasRare = 1u << 5
};

enum ScannedFlag : quint8 {
    ScanIsDirectory = 1u << 0,
    ScanIsVirtual = 1u << 1,
    ScanHasCrc = 1u << 2,
    ScanLinkBroken = 1u << 3,
    ScanReadError = 1u << 4
};

struct ScannedItemExtra {
    QString virtualPath;
    QString linkTarget;
    QString readErrorDetail;
    quint32 crc32 = 0;
    quint32 volumeSerial = 0;
    quint64 fileIndex = 0;
    quint32 hardLinkCount = 1;
};

struct ScannedItem {
    QString relativePath;
    qint64 size = -1;
    qint64 modifiedMs = -1;
    quint32 attributes = AttrNone;
    int extraIdx = -1;
    LinkKind linkKind = LinkKind::None;
    quint8 flags = 0;
};

struct ScannedBatch {
    QVector<ScannedItem> items;
    QVector<ScannedItemExtra> extras;

    void clear()
    {
        QVector<ScannedItem>().swap(items);
        QVector<ScannedItemExtra>().swap(extras);
    }
};

struct RarePairInfo {
    bool hasLeftCrc = false;
    bool hasRightCrc = false;
    bool leftReadError = false;
    bool rightReadError = false;
    quint32 leftCrc32 = 0;
    quint32 rightCrc32 = 0;
    quint32 leftVolumeSerial = 0;
    quint32 rightVolumeSerial = 0;
    quint64 leftFileIndex = 0;
    quint64 rightFileIndex = 0;
    QString leftReadErrorDetail;
    QString rightReadErrorDetail;
};

struct PairedWorkspace {
    QVector<FolderEntry> entries;
    QVector<quint8> flags;
    QHash<int, RarePairInfo> rare;
};

bool isSafeRelativePath(const QString& rel);
bool shouldInclude(const FolderCompareOptions& options, const QString& relativePath);
bool enumerateSideParallel(const QString& rootPath,
                           const FolderCompareOptions& options,
                           int workerCount,
                           ScannedBatch* outBatch,
                           std::atomic<quint64>* discoveredCount,
                           std::mutex* progressMutex,
                           FolderProgress* sharedProgress,
                           CancelCallback shouldCancel,
                           ProgressCallback onProgress,
                           bool* canceledOut);
void pairScannedBatches(ScannedBatch* leftBatch,
                        ScannedBatch* rightBatch,
                        PairedWorkspace* outWorkspace,
                        bool ignoreFolderStructure = false);
bool addSnapshotEntries(const QString& snapshotPath,
                        bool left,
                        const FolderCompareOptions& options,
                        ScannedBatch* outBatch,
                        FolderCompareResult* result,
                        CancelCallback shouldCancel,
                        ProgressCallback onProgress);
bool compareFoldersStreaming(const QString& leftRoot,
                             const QString& rightRoot,
                             const FolderCompareOptions& options,
                             int workerCount,
                             CancelCallback shouldCancel,
                             ProgressCallback onProgress,
                             EntryBatchCallback onBatch,
                             FolderCompareResult* result);

} // namespace detail
} // namespace foldercompare

#endif // BFC_FOLDERCOMPARER_INTERNAL_H
