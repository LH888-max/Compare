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
#include <memory>

namespace foldercompare {

class FolderScanCache;

enum EntryStatus {
    Equal,
    Different,
    LeftOnly,
    RightOnly,
    ReadError,
    LeftNewer,
    RightNewer
};

enum FileAttributeFlag : quint32 {
    AttrNone = 0u,
    AttrReadOnly = 1u << 0,
    AttrHidden = 1u << 1,
    AttrSystem = 1u << 2,
    AttrArchive = 1u << 3
};

enum class LinkKind : quint8 {
    None = 0,
    FileSymlink = 1,
    DirectorySymlink = 2,
    DirectoryJunction = 3,
    HardLink = 4
};

struct AttributeFilter {
    quint32 includeMask = AttrNone;
    quint32 excludeMask = AttrNone;

    bool isActive() const { return includeMask != AttrNone || excludeMask != AttrNone; }
    bool matches(quint32 attrs) const
    {
        return (attrs & includeMask) == includeMask && (attrs & excludeMask) == 0u;
    }
};

inline bool isDifferentStatus(EntryStatus status)
{
    return status == Different || status == LeftNewer || status == RightNewer;
}

inline bool isReparseLinkKind(LinkKind kind)
{
    return kind == LinkKind::FileSymlink
        || kind == LinkKind::DirectorySymlink
        || kind == LinkKind::DirectoryJunction;
}

struct FolderEntryExtra {
    QString leftLinkTarget;
    QString rightLinkTarget;
    QString leftVersion;
    QString rightVersion;
    quint32 leftHardLinkCount = 1;
    quint32 rightHardLinkCount = 1;
    bool leftLinkBroken = false;
    bool rightLinkBroken = false;
};

struct FolderEntry {
    FolderEntry();

    QString relativePath;
    QString rightRelativePath;
    QString leftPath;
    QString rightPath;
    QString detail;
    qint64 leftSize;
    qint64 rightSize;
    qint64 leftModifiedMs;
    qint64 rightModifiedMs;
    std::shared_ptr<FolderEntryExtra> extra;
    quint32 leftAttributes = AttrNone;
    quint32 rightAttributes = AttrNone;
    EntryStatus status;
    LinkKind leftLinkKind = LinkKind::None;
    LinkKind rightLinkKind = LinkKind::None;
    bool isDirectory;

    FolderEntryExtra& ensureExtra();
    QString leftLinkTarget() const;
    QString rightLinkTarget() const;
    QString leftVersion() const;
    QString rightVersion() const;
    quint32 leftHardLinkCount() const;
    quint32 rightHardLinkCount() const;
    bool leftLinkBroken() const;
    bool rightLinkBroken() const;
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
    bool compareAttributes = false;
    bool compareSymlinks = false;
    bool compareFileVersions = false;
    std::function<bool(const QString&, QString*)> versionExtractor;
    qint64 minFileSizeBytes = -1;
    qint64 maxFileSizeBytes = -1;
    qint64 minModifiedMs = -1;
    qint64 maxModifiedMs = -1;
    AttributeFilter attributeFilter;
    std::shared_ptr<FolderScanCache> scanCache;
    bool bypassScanCache = false;
    bool ignoreFolderStructure = false;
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
QString formatAttributes(quint32 attributes);
QString linkKindName(LinkKind kind);
bool matchesMetadataFilter(const FolderCompareOptions& options,
                           qint64 size,
                           qint64 modifiedMs,
                           quint32 attributes,
                           bool isVirtual = false);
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
