#ifndef BFC_TEXTINCREMENTALDIFF_H
#define BFC_TEXTINCREMENTALDIFF_H

#include "textcomparer.h"

#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>

namespace textcompare {

struct EditDelta {
    bool rightSide = false;
    int startLine0 = 0;         // 0-based line index in side's real lines
    int removedLineCount = 0;   // number of lines replaced/removed starting at startLine0
    QStringList insertedLines;  // replacement line bodies (without trailing '\n')
    QVector<QByteArray> insertedEols; // optional per-line raw EOL bytes (auto-inferred when empty)
};

struct IncrementalUpdateResult {
    bool applied = false;       // false => caller should fall back to full compare
    int affectedDiffStart = 0;
    int affectedDiffOldEnd = 0;
    int affectedDiffNewEnd = 0;
    TextCompareResult result;
};

class IncrementalDiffSession {
public:
    IncrementalDiffSession();
    ~IncrementalDiffSession();

    IncrementalDiffSession(const IncrementalDiffSession&) = delete;
    IncrementalDiffSession& operator=(const IncrementalDiffSession&) = delete;

    void clear();
    bool isValid() const;

    // Seed session from a pair of full texts and their baseline compare result.
    // Returns true if incremental fast-path is eligible for these options and inputs.
    bool reset(const QString& leftText,
               const QString& rightText,
               const TextCompareOptions& options,
               const TextCompareResult& baselineResult);

    // Apply a known line-level edit delta. Returns applied=false when a full
    // recompute is required (e.g. multiline comment state flip, huge edit, Patience conflict).
    IncrementalUpdateResult applyEdit(const EditDelta& delta,
                                      const TextCompareOptions& options,
                                      const CancelCallback& shouldCancel = CancelCallback());

    // Convenience entry: automatically extracts minimal single-side EditDelta via
    // linear prefix/suffix scan against the cached raw texts, then runs applyEdit().
    IncrementalUpdateResult updateFromTexts(const QString& newLeftText,
                                            const QString& newRightText,
                                            const TextCompareOptions& options,
                                            const CancelCallback& shouldCancel = CancelCallback());

    int leftLineCount() const;
    int rightLineCount() const;

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
};

} // namespace textcompare

#endif // BFC_TEXTINCREMENTALDIFF_H
