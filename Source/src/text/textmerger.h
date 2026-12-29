#ifndef TEXTMERGER_H
#define TEXTMERGER_H

#include "atomicdocumentwriter.h"
#include "textcodec.h"

#include <QByteArray>
#include <QMetaType>
#include <QString>
#include <QVector>
#include <QtGlobal>

#include <functional>

namespace textmerge {

inline constexpr quint64 kDefaultMaxInputBytes = 64ull * 1024ull * 1024ull;

struct MergeAnchor {
    bool rightSide = false;
    quint64 baseLine = 0;
    quint64 sideLine = 0;

    bool operator==(const MergeAnchor& other) const
    {
        return rightSide == other.rightSide
            && baseLine == other.baseLine
            && sideLine == other.sideLine;
    }
};

struct TextMergeOptions {
    TextMergeOptions();

    bool ignoreWhitespace;
    bool ignoreCase;
    bool ignoreComments;
    QStringList ignorePatterns;
    QStringList replacementRules;
    bool refineConflictHunks;
    bool enableIntraLineMerge;
    bool preferSubstantiveOverWhitespace;
    int lookaheadLines;
    quint64 maxInputBytes;
    quint64 maxOutputBytes;
    quint64 maxLines;
    QString leftLabel;
    QString baseLabel;
    QString rightLabel;
    QVector<MergeAnchor> anchors;
};

struct TextMergeConflict {
    TextMergeConflict();

    quint64 baseStartLine;
    quint64 baseEndLine;
    quint64 leftStartLine;
    quint64 leftEndLine;
    quint64 rightStartLine;
    quint64 rightEndLine;
    quint64 outputOffset;
    quint64 outputLength;
    QByteArray baseText;
    QByteArray leftText;
    QByteArray rightText;
};

enum class SectionSource {
    Common = 0,
    Left = 1,
    Right = 2,
    BothSame = 3,
    Conflict = 4,
    AutoMerged = 5
};

struct TextMergeSection {
    SectionSource source = SectionSource::Common;
    quint64 baseStartLine = 0;
    quint64 baseLineCount = 0;
    quint64 leftStartLine = 0;
    quint64 leftLineCount = 0;
    quint64 rightStartLine = 0;
    quint64 rightLineCount = 0;
    quint64 outputStartLine = 0;
    quint64 outputLineCount = 0;
    quint64 outputOffset = 0;
    quint64 outputLength = 0;
    int conflictIndex = -1;
    QByteArray baseText;
    QByteArray leftText;
    QByteArray rightText;
    QByteArray mergedText;
    QString resolutionNote;
};

struct TextMergeSummary {
    int autoLeftCount = 0;
    int autoRightCount = 0;
    int autoBothSameCount = 0;
    int autoMergedCount = 0;
    int conflictCount = 0;
};

struct TextMergeProgress {
    TextMergeProgress();

    quint64 totalInputBytes;
    quint64 inputBytesRead;
    quint64 conflictsFound;
};

struct TextMergeResult {
    TextMergeResult();

    bool ok;
    bool canceled;
    bool clean;
    QString error;
    QByteArray mergedText;
    textcodec::Encoding detectedEncoding = textcodec::Encoding::Utf8;
    bool detectedBom = false;
    QByteArray detectedLineEnding = QByteArray("\n");
    QVector<TextMergeConflict> conflicts;
    QVector<TextMergeSection> sections;
    TextMergeSummary summary;
    TextMergeProgress progress;
};

typedef std::function<bool()> CancelCallback;
typedef std::function<void(const TextMergeProgress&)> ProgressCallback;

TextMergeResult mergeTextFiles(const QString& basePath,
                               const QString& leftPath,
                               const QString& rightPath,
                               const TextMergeOptions& options = TextMergeOptions(),
                               CancelCallback shouldCancel = CancelCallback(),
                               ProgressCallback onProgress = ProgressCallback());

bool saveMergedText(const QString& path,
                    const QByteArray& mergedText,
                    QString* error = 0,
                    const atomicwriter::FileSnapshot* expectedSnapshot = nullptr,
                    atomicwriter::FileSnapshot* updatedSnapshot = nullptr);

} // namespace textmerge

Q_DECLARE_METATYPE(QVector<textmerge::TextMergeConflict>)
Q_DECLARE_METATYPE(QVector<textmerge::TextMergeSection>)

#endif // TEXTMERGER_H
