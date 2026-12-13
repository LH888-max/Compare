#ifndef TEXTPATCH_H
#define TEXTPATCH_H

#include <QString>
#include <QStringList>
#include <QVector>

namespace textpatch {

struct PatchOptions {
    int contextLines = 3;
    QString leftLabel;
    QString rightLabel;
};

struct PatchHunk {
    int oldStart = 0;
    int oldCount = 0;
    int newStart = 0;
    int newCount = 0;
    QString header;
    QStringList lines;
};

struct PatchFileEntry {
    QString oldPath;
    QString newPath;
    QVector<PatchHunk> hunks;
};

struct ParsedPatch {
    bool ok = false;
    QString error;
    QVector<PatchFileEntry> files;
};

enum class HunkApplyStatus {
    ExactMatch,
    FuzzyOffset,
    Conflict
};

struct HunkApplyReport {
    int hunkIndex = 0;
    int expectedLine = 0;
    int appliedLine = 0;
    int lineOffset = 0;
    HunkApplyStatus status = HunkApplyStatus::ExactMatch;
    QString detail;
};

struct PatchApplyResult {
    bool ok = false;
    bool hasConflicts = false;
    QString error;
    QString patchedText;
    int appliedHunks = 0;
    int offsetHunks = 0;
    int conflictHunks = 0;
    QVector<HunkApplyReport> reports;
};

QString buildUnifiedPatchFromText(const QString& leftText,
                                  const QString& rightText,
                                  const PatchOptions& options = PatchOptions());

bool buildUnifiedPatchFromFiles(const QString& leftPath,
                                const QString& rightPath,
                                const PatchOptions& options,
                                QString* patchOut,
                                QString* error = nullptr);

bool saveUnifiedPatch(const QString& patchPath,
                      const QString& patchText,
                      QString* error = nullptr);

ParsedPatch parseUnifiedPatch(const QString& patchText);

PatchApplyResult applyPatchToText(const QString& sourceText,
                                  const PatchFileEntry& entry,
                                  bool reverse = false,
                                  int maxFuzzOffset = 50);

PatchApplyResult applyPatchToFile(const QString& targetPath,
                                  const PatchFileEntry& entry,
                                  bool reverse = false,
                                  bool dryRun = false,
                                  int maxFuzzOffset = 50);

} // namespace textpatch

#endif // TEXTPATCH_H
