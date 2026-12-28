#ifndef BFC_STRUCTUREDSEMANTIC_H
#define BFC_STRUCTUREDSEMANTIC_H

#include "textcomparer.h"

#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

namespace semantic {

constexpr int kMaxSemanticInputChars = 16 * 1024 * 1024;
constexpr int kMaxSemanticOutputChars = 32 * 1024 * 1024;
constexpr int kMaxSemanticDepth = 128;

struct Node {
    enum Kind {
        Null,
        Bool,
        Number,
        String,
        Array,
        Object,
        XmlElement,
        XmlText,
        XmlCData,
        XmlComment,
        XmlPI,
        XmlDtd
    };

    Kind kind = Null;
    bool boolVal = false;
    bool multiline = false;
    QString key;          // XML element tag name or PI target
    QString textVal;      // Exact number lexeme, decoded string, or XML text/cdata/comment/PI data/DTD
    QVector<Node> children;                          // Array items or XML element child nodes
    QVector<QPair<QString, Node>> entries;           // Object entries (JSON/YAML/TOML/INI)
    QVector<QPair<QString, QString>> xmlNsDecls;     // (prefix, uri)
    QVector<QPair<QString, QString>> xmlAttrs;       // (qualifiedName, value)
};

struct Document {
    textcompare::StructuredFormat format = textcompare::StructuredFormat::None;
    bool ok = false;
    QString error;
    Node root;
    bool isMultiDocYaml = false;
    bool hasXmlDecl = false;
    QString xmlVersion;
    bool xmlStandalone = false;
};

enum class DiffStatus {
    Equal,
    Modified,
    LeftOnly,
    RightOnly
};

struct PathStep {
    enum Kind {
        Root,
        Key,
        Index,
        XmlAttr,
        XmlChildIndex,
        XmlChildKey
    };

    Kind kind = Root;
    QString name;        // Object key, XML tag, or XML attribute name
    QString matchAttr;   // For XmlChildKey
    QString matchValue;  // For XmlChildKey
    QString matchAttr2;  // Optional secondary discriminator (e.g. CLDR @alt)
    QString matchValue2;
    int index = -1;      // Array index or XML occurrence index (0-based)
};

struct DiffNode {
    DiffStatus status = DiffStatus::Equal;
    bool ownDiff = false;
    int leafDiffCount = 0;
    QString key;
    QString path;
    QVector<PathStep> steps;
    QString displayType;
    QString leftValue;
    QString rightValue;
    QVector<DiffNode> children;
};

struct DiffOptions {
    bool ignoreXmlComments = true;
    bool caseInsensitiveKeys = false; // Automatically forced true for INI
};

struct DiffResult {
    bool ok = false;
    QString error;
    textcompare::StructuredFormat format = textcompare::StructuredFormat::None;
    int totalLeafDiffs = 0;
    int modifiedCount = 0;
    int leftOnlyCount = 0;
    int rightOnlyCount = 0;
    DiffNode root;
};

struct YamlDocSlice {
    int index = 0;
    int startLine = 1;
    int endLine = 1;
    QString rawText;
    QString label;
    bool hasExplicitStart = false;
    bool hasTrailingNewline = false;
};

struct CapturedNode {
    bool existed = false;
    bool isXmlAttr = false;
    int insertIndex = -1;
    QString key;
    Node node;
    QString attrVal;
};

// Format-specific parse/serialize (internal helpers shared across TUs)
bool parseJsonDocument(const QString& input, Document* docOut);
bool serializeJsonDocument(const Document& doc, QString* out, QString* error = nullptr);

bool parseXmlDocument(const QString& input, Document* docOut);
bool serializeXmlDocument(const Document& doc, QString* out, QString* error = nullptr);

bool parseIniDocument(const QString& input, Document* docOut);
bool serializeIniDocument(const Document& doc, QString* out, QString* error = nullptr);

bool parseYamlDocument(const QString& input, Document* docOut);
bool serializeYamlDocument(const Document& doc, QString* out, QString* error = nullptr);
bool splitYamlDocuments(const QString& input, QVector<YamlDocSlice>* out);
QString joinYamlDocumentSlices(const QVector<YamlDocSlice>& slices);
QString replaceYamlDocumentSlice(const QVector<YamlDocSlice>& slices,
                                 int docIndex,
                                 const QString& newBody);
QString yamlDocMatchKey(const Node& docNode);
QString yamlDocNodeDisplayKey(const Node& docNode, int index);

bool parseTomlDocument(const QString& input, Document* docOut);
bool serializeTomlDocument(const Document& doc, QString* out, QString* error = nullptr);

int findXmlChildIndex(const Node& parent, const PathStep& step);
int findObjectEntryIndex(const Node& parent, const QString& key, bool caseInsensitive);

// Public unified API
bool parseDocument(const QString& input,
                   textcompare::StructuredFormat format,
                   Document* docOut);

bool serializeDocument(const Document& doc,
                       QString* out,
                       QString* error = nullptr);

bool canonicalizeText(const QString& input,
                      textcompare::StructuredFormat format,
                      QString* formattedOut,
                      QString* warningOut = nullptr);

DiffResult diffDocuments(const Document& leftDoc,
                         const Document& rightDoc,
                         const DiffOptions& options = DiffOptions());

bool applySubtreeMerge(Document* targetDoc,
                       const Document& sourceDoc,
                       const QVector<PathStep>& steps,
                       QString* error = nullptr);

bool captureNodeAtSteps(const Document& doc,
                        const QVector<PathStep>& steps,
                        CapturedNode* out);

bool applyCapturedNode(Document* doc,
                       const QVector<PathStep>& steps,
                       const CapturedNode& snap,
                       bool replaceInPlace = true,
                       QString* error = nullptr);

bool stepsEqual(const QVector<PathStep>& a, const QVector<PathStep>& b);

void sortMergeStepsSafe(const QVector<QVector<PathStep>>& input,
                        const Document& targetDoc,
                        const Document& sourceDoc,
                        QVector<QVector<PathStep>>* out);

bool patchDocumentText(const QString& originalText,
                       const Document& originalDoc,
                       const Document& targetDoc,
                       QString* out,
                       bool* usedFallback = nullptr,
                       QString* error = nullptr);

const Node* findNodeBySteps(const Document& doc,
                            const QVector<PathStep>& steps,
                            bool* isXmlAttr = nullptr,
                            QString* attrValOut = nullptr);

void collectDiffPaths(const DiffNode& node, QVector<QVector<PathStep>>* out);

QString formatNodeSummary(const Node& node);
QString nodeTypeLabel(const Node& node);
QString statusLabel(DiffStatus status);
QString formatJsonPathChild(const QString& parentPath, const QString& key);
QString formatJsonPathIndex(const QString& parentPath, int index);
QString jsonEscape(const QString& s);
bool isSemanticNumberLexeme(const QString& s);

} // namespace semantic

#endif // BFC_STRUCTUREDSEMANTIC_H
