#ifndef BFC_FOLDERPAIREVAL_H
#define BFC_FOLDERPAIREVAL_H

#include "foldercomparer_internal.h"

#include <QString>

#include <atomic>
#include <functional>

namespace foldercompare {
namespace detail {

void evaluateEntryInPlace(FolderEntry& entry,
                          quint8 pairFlags,
                          const RarePairInfo* rare,
                          const QString& leftRootPrefix,
                          const QString& rightRootPrefix,
                          const FolderCompareOptions& options,
                          std::atomic<quint64>* bytesCompared,
                          const CancelCallback& shouldCancel,
                          const std::function<void()>& reportProgress,
                          bool* canceledOut);

void applyAlignmentOverrides(const AlignmentOverrideMatcher& matcher,
                             PairedWorkspace* workspace);

void filterWorkspaceByMetadata(const FolderCompareOptions& options,
                               PairedWorkspace* workspace);

} // namespace detail
} // namespace foldercompare

#endif // BFC_FOLDERPAIREVAL_H
