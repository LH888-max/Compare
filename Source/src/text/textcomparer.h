#ifndef TEXTCOMPARER_H
#define TEXTCOMPARER_H

#include <QString>
#include <QStringList>
#include <QVector>
#include <QMetaType>
#include <QtGlobal>

#include <functional>

namespace textcompare {

enum DifferenceKind {
    Modified,
    LeftOnly,
    RightOnly
};

enum class AlignMode {
    Standard,
    Myers,
    Patience,
    Unaligned,
    Unsorted
};

enum class StructuredFormat {
    None,
    Auto,
    Json,
    Yaml,
    Toml,
    Xml,
    Ini
};

struct TextDifference {
    TextDifference();

    DifferenceKind kind;
    quint64 lineA;
    quint64 lineB;
    quint64 insertionLineA;
    quint64 insertionLineB;
    quint64 offsetA;
    quint64 offsetB;
    QString textA;
    QString textB;
    bool minor;
    bool moved;
    bool movedModified;
    int movedBlockId;
    quint64 movedPairLine;
};

struct InlineDifferenceRange {
    InlineDifferenceRange();

    int start;
    int length;
};

struct InlineDifference {
    InlineDifference();

    QVector<InlineDifferenceRange> rangesA;
    QVector<InlineDifferenceRange> rangesB;
    bool boundedFallback;
};

struct InlineAlignment {
    InlineAlignment();

    QString textA;
    QString textB;
    bool truncated;
};

enum class InlineDiffMode {
    Word,
    Character
};

struct ManualAlignment {
    enum Kind {
        AlignLines,
        IsolateLeftLines,
        IsolateRightLines
    };

    Kind kind = AlignLines;
    quint64 firstLineA = 0;
    quint64 lastLineA = 0;
    quint64 firstLineB = 0;
    quint64 lastLineB = 0;

    bool operator==(const ManualAlignment& other) const
    {
        return kind == other.kind
            && firstLineA == other.firstLineA
            && lastLineA == other.lastLineA
            && firstLineB == other.firstLineB
            && lastLineB == other.lastLineB;
    }
};

struct TextCompareOptions {
    TextCompareOptions();

    bool ignoreWhitespace;
    bool ignoreLeadWs;
    bool ignoreInnerWs;
    bool ignoreTrailWs;
    bool ignoreCase;
    bool compareEol;
    bool ignoreComments;
    bool ignoreStrings;
    bool ignoreNumbers;
    bool ignoreIdentifiers;
    bool ignorePreprocessor;
    InlineDiffMode inlineDiffMode;
    bool orphansImportant;
    bool hideMinor;
    QStringList ignorePatterns;
    QStringList replacementRules;
    bool detectMovedBlocks;
    StructuredFormat structuredFormat;
    AlignMode alignMode;
    int skewTolerance;
    bool useCloseness;
    bool neverAlignDiffs;
    int lookaheadLines;
    qint64 maxSegmentBytes;
    quint64 maxDifferences;
    bool stopAfterMaxDifferences;
    QString languageHintPath;
    QString leftEncodingOverride;
    QString rightEncodingOverride;
    QVector<ManualAlignment> manualAlignments;
};

struct TextProgress {
    TextProgress();

    quint64 sizeA;
    quint64 sizeB;
    quint64 bytesReadA;
    quint64 bytesReadB;
    quint64 differencesFound;
    quint64 minorFound;
};

struct TextCompareResult {
    TextCompareResult();

    bool ok;
    bool canceled;
    bool equal;
    bool maxDifferencesReached;
    QString error;
    QString notice;
    TextProgress progress;
    QVector<TextDifference> differences;
};

typedef std::function<bool()> CancelCallback;
typedef std::function<void(const TextProgress&)> ProgressCallback;

TextCompareResult compareTextFiles(const QString& pathA,
                                   const QString& pathB,
                                   const TextCompareOptions& options = TextCompareOptions(),
                                   CancelCallback shouldCancel = CancelCallback(),
                                   ProgressCallback onProgress = ProgressCallback());

TextCompareResult compareTextContents(const QString& textA,
                                      const QString& textB,
                                      const TextCompareOptions& options = TextCompareOptions(),
                                      CancelCallback shouldCancel = CancelCallback(),
                                      ProgressCallback onProgress = ProgressCallback());

QString differenceKindName(DifferenceKind kind);
QString alignModeKey(AlignMode mode);
AlignMode parseAlignMode(const QString& key, bool* ok = 0);
QString alignModeLabel(AlignMode mode);
QString structuredFormatKey(StructuredFormat format);
StructuredFormat parseStructuredFormat(const QString& key, bool* ok = 0);
QString structuredFormatLabel(StructuredFormat format);
StructuredFormat detectStructuredFormat(const QString& path);
bool preprocessStructuredText(const QString& input,
                              StructuredFormat format,
                              QString* formattedOut,
                              QString* warningOut = nullptr);
bool isDocumentTextPath(const QString& path);
bool extractDocumentText(const QString& path, QString* textOut, QString* error = nullptr);
bool manualAlignmentConflicts(const QVector<ManualAlignment>& existing,
                              const ManualAlignment& candidate);

InlineDifference compareInlineText(const QString& textA,
                                   const QString& textB,
                                   const TextCompareOptions& options = TextCompareOptions());

InlineAlignment alignInlineText(const QString& textA,
                                const QString& textB,
                                const TextCompareOptions& options = TextCompareOptions(),
                                int maxColumns = 96);

} // namespace textcompare

Q_DECLARE_METATYPE(QVector<textcompare::TextDifference>)
Q_DECLARE_METATYPE(textcompare::TextProgress)

#endif // TEXTCOMPARER_H
