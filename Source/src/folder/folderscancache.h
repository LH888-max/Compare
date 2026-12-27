#ifndef BFC_FOLDERSCANCACHE_H
#define BFC_FOLDERSCANCACHE_H

#include "foldercomparer.h"

#include <QString>
#include <QStringList>
#include <QVector>
#include <QtGlobal>

#include <mutex>

namespace foldercompare {

struct CachedScanItem {
    QString relativePath;
    QString virtualPath;
    qint64 size = -1;
    qint64 modifiedMs = -1;
    qint64 rawSize = -1;
    qint64 rawModifiedMs = -1;
    quint32 attributes = AttrNone;
    quint32 crc32 = 0;
    LinkKind linkKind = LinkKind::None;
    QString linkTarget;
    quint32 volumeSerial = 0;
    quint64 fileIndex = 0;
    quint32 hardLinkCount = 1;
    bool hasCrc = false;
    bool isDirectory = false;
    bool isHidden = false;
    bool isVirtual = false;
    bool linkBroken = false;
    bool readError = false;
    QString readErrorDetail;
};

struct ScanCacheStats {
    quint64 hits = 0;
    quint64 misses = 0;
    quint64 cachedSides = 0;
    quint64 cachedEntries = 0;
};

class FolderScanCache final {
public:
    explicit FolderScanCache(int maxSides = 2, int maxEntriesPerSide = 1000000);
    ~FolderScanCache() = default;

    FolderScanCache(const FolderScanCache&) = delete;
    FolderScanCache& operator=(const FolderScanCache&) = delete;

    [[nodiscard]] bool hasCached(const QString& rootPath,
                                 bool expandArchives,
                                 bool needHardLinks,
                                 const QStringList& currentPrunedExcludes) const;

    [[nodiscard]] bool lookup(const QString& rootPath,
                              bool expandArchives,
                              bool needHardLinks,
                              const QStringList& currentPrunedExcludes,
                              QVector<CachedScanItem>* outItems);

    void store(const QString& rootPath,
               bool expandArchives,
               bool hasHardLinks,
               const QStringList& prunedExcludes,
               QVector<CachedScanItem> items);

    void invalidateRoot(const QString& rootPath);
    void invalidateAll();

    ScanCacheStats stats() const;
    void resetStats();

private:
    struct CachedSide {
        QString normalizedRoot;
        bool expandArchives = false;
        bool hasHardLinks = false;
        QStringList prunedExcludes;
        QVector<CachedScanItem> items;
        quint64 lastUsedTick = 0;
    };

    static QString normalizeRootKey(const QString& rootPath);
    static bool excludesCompatible(const QStringList& cachedPruned,
                                   const QStringList& currentPruned);

    mutable std::mutex mutex_;
    QVector<CachedSide> sides_;
    int maxSides_ = 2;
    int maxEntriesPerSide_ = 1000000;
    quint64 tick_ = 0;
    quint64 hits_ = 0;
    quint64 misses_ = 0;
};

} // namespace foldercompare

#endif // BFC_FOLDERSCANCACHE_H
