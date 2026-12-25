#ifndef BFC_TEXTMOVEDETECT_H
#define BFC_TEXTMOVEDETECT_H

#include "textcomparer.h"

#include <QVector>

namespace textcompare {

// Two-phase bounded move detector for text comparison differences:
// Phase 1: exact multi-line (or unique long-line) sub-block extraction across
//          contiguous or mixed LeftOnly/RightOnly runs.
// Phase 2: moved-with-edit approximate block matching (>= 70% line/token
//          similarity, >= 3 non-empty lines) with per-line correspondence.
void annotateMovedBlocks(QVector<TextDifference>* differences,
                         const TextCompareOptions& options = TextCompareOptions(),
                         const CancelCallback& shouldCancel = CancelCallback());

} // namespace textcompare

#endif // BFC_TEXTMOVEDETECT_H
