#ifndef FOLDERCOMPARER_H
#define FOLDERCOMPARER_H

#include "folderalignoverride.h"

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QMetaType>
#include <QtGlobal>

#include <functional>

namespace foldercompare {

enum EntryStatus {
    Equal,
    Different,
    LeftOnly,
    RightOnly,
    ReadError,
    LeftNewer,
    RightNewer
};

inline bool isDifferentStatus(EntryStatus status)
{
    return status == Different || status == LeftNewer || status == RightNewer;
}

struct FolderEntry {
    FolderEntry();

    QString relativePath;
    QString rightRelativePath;
    QString leftPath;
    QString rightPath;
    qint64 leftSize;
    qint64 rightSize;
    qint64 leftModifiedMs;
    qint64 rightModifiedMs;
    EntryStatus status;
    QString detail;
    bool isDirectory;
};

struct FolderProgress {
    FolderProgress();

    bool enumerating;
    quint64 filesTotal;
    quint64 filesProcessed;
    quint64 bytesTotal;
    quint64 bytesCompared;
};

struct FolderCompareOptions {
    FolderCompareOptions();

    bool compareContent;
    bool compareModifiedTimes;
    qint64 modifiedTimeToleranceSeconds;
    qint64 blockSize;
    QStringList includePatterns;
    QStringList excludePatterns;
    bool includeHidden;
    bool compareEmptyDirs;
    bool ignoreDstHour;
    bool compareRules;
    bool rulesIgnoreWhitespace;
    bool rulesIgnoreCase;
    bool rulesIgnoreEol;
    bool rulesIgnoreComments;
    bool rulesStructuredNormalize = false;
    QStringList rulesIgnorePatterns;
    QVector<AlignmentOverrideRule> alignmentOverrides;
    bool expandArchives;
    int maxThreads = 0;
};

struct DirectorySummary {
    int leftFileCount = 0;
    int rightFileCount = 0;
    qint64 leftTotalBytes = 0;
    qint64 rightTotalBytes = 0;
    qint64 leftNewestMs = -1;
    qint64 rightNewestMs = -1;
    int equalCount = 0;
    int diffCount = 0;
    int leftOnlyCount = 0;
    int rightOnlyCount = 0;
    int leftNewerCount = 0;
    int rightNewerCount = 0;
    int readErrorCount = 0;
    bool hasLeftEmptyDir = false;
    bool hasRightEmptyDir = false;
    EntryStatus status = Equal;
};

struct SnapshotEntry {
    QString relativePath;
    qint64 size = 0;
    qint64 modifiedMs = -1;
    quint32 crc32 = 0;
    bool isDirectory = false;
};

struct FolderCompareResult {
    FolderCompareResult();

    bool ok;
    bool canceled;
    QString error;
    int readErrorCount = 0;
    QString firstReadError;
    FolderProgress progress;
    QVector<FolderEntry> entries;
};

typedef std::function<bool()> CancelCallback;
typedef std::function<void(const FolderProgress&)> ProgressCallback;
typedef std::function<void(const QVector<FolderEntry>&)> EntryBatchCallback;

FolderCompareResult compareFolders(const QString& leftRoot,
                                   const QString& rightRoot,
                                   const FolderCompareOptions& options = FolderCompareOptions(),
                                   CancelCallback shouldCancel = CancelCallback(),
                                   ProgressCallback onProgress = ProgressCallback(),
                                   EntryBatchCallback onBatch = EntryBatchCallback());

bool isInternalBackupPath(const QString& relativePath);
qint64 effectiveTimeDeltaMs(qint64 leftMs,
                            qint64 rightMs,
                            qint64 toleranceMs,
                            bool ignoreDstHour);
bool matchesPatterns(const QStringList& patterns, const QString& relativePath);
bool shouldExcludeDirectory(const FolderCompareOptions& options, const QString& relativeDir);
bool shouldIncludePath(const FolderCompareOptions& options, const QString& relativePath);
QHash<QString, DirectorySummary> summarizeDirectories(const QVector<FolderEntry>& entries);
QHash<QString, DirectorySummary> summarizeDirectoriesSubset(const QVector<FolderEntry>& entries,
                                                            const QVector<int>& indices);

QString statusName(EntryStatus status);
bool touchFile(const QString& path, qint64 modifiedMs, QString* error = nullptr);
bool setFileReadOnly(const QString& path, bool readOnly, QString* error = nullptr);
bool isSnapshotPath(const QString& path);
bool computeFileCrc32(const QString& filePath,
                      quint32* crcOut,
                      QString* error = nullptr,
                      CancelCallback shouldCancel = CancelCallback());
bool saveFolderSnapshot(const QString& rootDir,
                        const QString& snapshotPath,
                        const FolderCompareOptions& options = FolderCompareOptions(),
                        QString* error = nullptr,
                        CancelCallback shouldCancel = CancelCallback());
bool loadFolderSnapshot(const QString& snapshotPath,
                        QVector<SnapshotEntry>* entries,
                        QString* error = nullptr);

} // namespace foldercompare

Q_DECLARE_METATYPE(QVector<foldercompare::FolderEntry>)

#endif // FOLDERCOMPARER_H
