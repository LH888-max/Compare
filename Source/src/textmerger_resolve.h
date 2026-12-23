#ifndef BFC_TEXTMERGER_RESOLVE_H
#define BFC_TEXTMERGER_RESOLVE_H

#include "textlexer.h"
#include "textmerger.h"

#include <QByteArray>
#include <QString>
#include <QVector>

namespace textmerge {
namespace detail {

struct ResolvedSubHunk {
    SectionSource source = SectionSource::Conflict;
    int baseOffset = 0;
    int baseCount = 0;
    int leftOffset = 0;
    int leftCount = 0;
    int rightOffset = 0;
    int rightCount = 0;
    QByteArray mergedBytes;
    QByteArray baseBytes;
    QByteArray leftBytes;
    QByteArray rightBytes;
    QString resolutionNote;
};

// Attempts intra-hunk resolution of a 3-way conflict cluster:
//   L1: zdiff3-style common & both-same prefix/suffix trimming + internal 3-way anchor splitting
//   L2: strict non-overlapping token-level intra-line 3-way merge (>= 1 non-ws anchor token between edits)
//   L3: optional whitespace-only deference (off by default)
// Guarantees conservation invariant: sums of baseCount/leftCount/rightCount across returned sub-hunks
// strictly equal baseLines.size()/leftLines.size()/rightLines.size().
QVector<ResolvedSubHunk> resolveConflictCluster(const QVector<QByteArray>& baseLines,
                                                const QVector<QByteArray>& leftLines,
                                                const QVector<QByteArray>& rightLines,
                                                const QByteArray& lineEnding,
                                                const TextMergeOptions& options,
                                                textlexer::Language language);

} // namespace detail
} // namespace textmerge

#endif // BFC_TEXTMERGER_RESOLVE_H
