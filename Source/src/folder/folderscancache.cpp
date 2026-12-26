#include "folderscancache.h"

#include <QDir>
#include <QFileInfo>

namespace foldercompare {

FolderScanCache::FolderScanCache(int maxSides, int maxEntriesPerSide)
    : maxSides_(qBound(1, maxSides, 16)),
      maxEntriesPerSide_(qBound(1000, maxEntriesPerSide, 5000000))
{
}

QString FolderScanCache::normalizeRootKey(const QString& rootPath)
{
    QString key = QDir::fromNativeSeparators(QDir::cleanPath(QFileInfo(rootPath).absoluteFilePath()));
#ifdef Q_OS_WIN
    key = key.toCaseFolded();
#endif
    return key;
}

bool FolderScanCache::excludesCompatible(const QStringList& cachedPruned,
                                         const QStringList& currentPruned)
{
    if (cachedPruned.isEmpty()) {
        return true;
    }
    for (const QString& pat : cachedPruned) {
        bool found = false;
        for (const QString& cur : currentPruned) {
            if (pat.compare(cur, Qt::CaseInsensitive) == 0) {
                found = true;
                break;
            }
        }
        if (!found) {
            return false;
        }
    }
    return true;
}

bool FolderScanCache::hasCached(const QString& rootPath,
                                bool expandArchives,
                                bool needHardLinks,
                                const QStringList& currentPrunedExcludes) const
{
    const QString key = normalizeRootKey(rootPath);
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = 0; i < sides_.size(); ++i) {
        const CachedSide& side = sides_.at(i);
        if (side.normalizedRoot == key
            && side.expandArchives == expandArchives
            && (!needHardLinks || side.hasHardLinks)
            && excludesCompatible(side.prunedExcludes, currentPrunedExcludes)) {
            return true;
        }
    }
    return false;
}

bool FolderScanCache::lookup(const QString& rootPath,
                             bool expandArchives,
                             bool needHardLinks,
                             const QStringList& currentPrunedExcludes,
                             QVector<CachedScanItem>* outItems)
{
    const QString key = normalizeRootKey(rootPath);
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = 0; i < sides_.size(); ++i) {
        CachedSide& side = sides_[i];
        if (side.normalizedRoot == key
            && side.expandArchives == expandArchives
            && (!needHardLinks || side.hasHardLinks)
            && excludesCompatible(side.prunedExcludes, currentPrunedExcludes)) {
            side.lastUsedTick = ++tick_;
            ++hits_;
            if (outItems) {
                *outItems = side.items;
            }
            return true;
        }
    }
    ++misses_;
    return false;
}

void FolderScanCache::store(const QString& rootPath,
                            bool expandArchives,
                            bool hasHardLinks,
                            const QStringList& prunedExcludes,
                            QVector<CachedScanItem> items)
{
    if (items.size() > maxEntriesPerSide_) {
        return;
    }
    const QString key = normalizeRootKey(rootPath);
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = 0; i < sides_.size(); ++i) {
        if (sides_[i].normalizedRoot == key) {
            sides_[i].expandArchives = expandArchives;
            sides_[i].hasHardLinks = hasHardLinks;
            sides_[i].prunedExcludes = prunedExcludes;
            sides_[i].items = std::move(items);
            sides_[i].lastUsedTick = ++tick_;
            return;
        }
    }
    if (sides_.size() >= maxSides_) {
        int evictIndex = 0;
        for (int i = 1; i < sides_.size(); ++i) {
            if (sides_[i].lastUsedTick < sides_[evictIndex].lastUsedTick) {
                evictIndex = i;
            }
        }
        sides_.removeAt(evictIndex);
    }
    CachedSide entry;
    entry.normalizedRoot = key;
    entry.expandArchives = expandArchives;
    entry.hasHardLinks = hasHardLinks;
    entry.prunedExcludes = prunedExcludes;
    entry.items = std::move(items);
    entry.lastUsedTick = ++tick_;
    sides_.append(std::move(entry));
}

void FolderScanCache::invalidateRoot(const QString& rootPath)
{
    const QString key = normalizeRootKey(rootPath);
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = sides_.size() - 1; i >= 0; --i) {
        if (sides_[i].normalizedRoot == key) {
            sides_.removeAt(i);
        }
    }
}

void FolderScanCache::invalidateAll()
{
    std::lock_guard<std::mutex> lock(mutex_);
    sides_.clear();
}

ScanCacheStats FolderScanCache::stats() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    ScanCacheStats s;
    s.hits = hits_;
    s.misses = misses_;
    s.cachedSides = static_cast<quint64>(sides_.size());
    for (const CachedSide& side : sides_) {
        s.cachedEntries += static_cast<quint64>(side.items.size());
    }
    return s;
}

void FolderScanCache::resetStats()
{
    std::lock_guard<std::mutex> lock(mutex_);
    hits_ = 0;
    misses_ = 0;
}

} // namespace foldercompare
