#ifndef BFC_STRUCTURED_MERGE_H
#define BFC_STRUCTURED_MERGE_H

#include "structuredsemantic.h"
#include "textcodec.h"

#include <QByteArray>
#include <QString>
#include <QVector>

namespace semantic {

enum class MergeNodeStatus {
    Unchanged = 0,
    AutoLeft = 1,
    AutoRight = 2,
    AutoBothSame = 3,
    Conflict = 4,
    Resolved = 5
};

enum class MergeChoice {
    Auto = 0,
    Base = 1,
    Left = 2,
    Right = 3,
    BothLeftFirst = 4,
    BothRightFirst = 5
};

struct MergeNode {
    MergeNodeStatus status = MergeNodeStatus::Unchanged;
    MergeChoice choice = MergeChoice::Auto;
    bool ownChange = false;
    bool isContainer = false;
    bool isXmlAttr = false;
    bool isDeletedInOutput = false;
    int conflictCount = 0;
    int autoMergedCount = 0;

    QString key;
    QString path;
    QString displayType;
    QString conflictReason;

    bool hasBase = false;
    bool hasLeft = false;
    bool hasRight = false;

    QString baseSummary;
    QString leftSummary;
    QString rightSummary;
    QString mergedSummary;

    // Semantic payloads for lossless tree reconstruction on user choice change
    Node::Kind containerKind = Node::Null;
    QString xmlTag;
    QVector<QPair<QString, QString>> mergedXmlNsDecls;

    Node baseNode;
    Node leftNode;
    Node rightNode;
    Node mergedNode;

    QString baseAttrVal;
    QString leftAttrVal;
    QString rightAttrVal;
    QString mergedAttrVal;

    // For array conflict ranges where BothLeftFirst / BothRightFirst expands multiple items
    QVector<Node> baseItems;
    QVector<Node> leftItems;
    QVector<Node> rightItems;
    bool isArraySlice = false;

    QVector<MergeNode> children;
};

struct StructuredMergeOptions {
    textcompare::StructuredFormat format = textcompare::StructuredFormat::Auto;
    bool ignoreXmlComments = true;
    bool caseInsensitiveKeys = false;
    bool smartArrayMatching = true;
    bool preferLeftFormatting = true;
};

struct StructuredMergeResult {
    bool ok = false;
    bool clean = false;
    bool usedFallbackSerializer = false;
    bool hasBase = true;
    textcompare::StructuredFormat format = textcompare::StructuredFormat::None;
    QString error;

    textcodec::Encoding detectedEncoding = textcodec::Encoding::Utf8;
    bool detectedBom = false;
    QByteArray detectedLineEnding = QByteArray("\n");

    QString baseRawText;
    QString leftRawText;
    QString rightRawText;

    Document baseDoc;
    Document leftDoc;
    Document rightDoc;
    Document mergedDoc;

    QString mergedText;

    int autoLeftCount = 0;
    int autoRightCount = 0;
    int autoBothSameCount = 0;
    int resolvedCount = 0;
    int conflictCount = 0;

    MergeNode root;
};

bool nodesSemanticallyEqual(const Node& a,
                            const Node& b,
                            bool ignoreXmlComments = true,
                            bool caseInsensitiveKeys = false);

StructuredMergeResult mergeDocumentsThreeWay(const QString& baseText,
                                             const QString& leftText,
                                             const QString& rightText,
                                             const StructuredMergeOptions& options = StructuredMergeOptions());

StructuredMergeResult mergeFilesThreeWay(const QString& basePath,
                                         const QString& leftPath,
                                         const QString& rightPath,
                                         const StructuredMergeOptions& options = StructuredMergeOptions());

bool setMergeNodeChoice(StructuredMergeResult* result,
                        const QString& nodePath,
                        MergeChoice choice,
                        QString* error = nullptr);

bool applyChoiceToAllConflicts(StructuredMergeResult* result,
                               MergeChoice choice,
                               QString* error = nullptr);

bool rebuildMergedOutput(StructuredMergeResult* result, QString* error = nullptr);

void collectMergeConflictPaths(const MergeNode& node, QVector<QString>* out);
void collectMergeChangedPaths(const MergeNode& node, QVector<QString>* out);
const MergeNode* findMergeNodeByPath(const MergeNode& root, const QString& path);

QString mergeNodeStatusLabel(MergeNodeStatus status);
QString mergeChoiceLabel(MergeChoice choice);

} // namespace semantic

#endif // BFC_STRUCTURED_MERGE_H
