#ifndef BFC_STRUCTURED_MERGE_INTERNAL_H
#define BFC_STRUCTURED_MERGE_INTERNAL_H

#include "structured_merge.h"

namespace semantic {
namespace merge_detail {

inline QString zh(const char* s)
{
    return QString::fromUtf8(s);
}

QString normMergeKey(const QString& key, bool ci);
QString nodeFingerprint(const Node& node, bool ignoreXmlComments, bool ci);
QString extractObjectMatchKey(const Node& node, const QString& fieldName, bool multiDocYaml);

MergeNode makeSingleSideLeaf(const Node* base,
                             const Node* left,
                             const Node* right,
                             const QString& key,
                             const QString& path,
                             const StructuredMergeOptions& opts,
                             bool hasBaseDoc);

MergeNode mergeNodeThreeWay(const Node* base,
                            const Node* left,
                            const Node* right,
                            const QString& key,
                            const QString& path,
                            const StructuredMergeOptions& opts,
                            bool hasBaseDoc,
                            bool isMultiDocRoot);

MergeNode mergeArrayThreeWay(const Node* base,
                             const Node* left,
                             const Node* right,
                             const QString& key,
                             const QString& path,
                             const StructuredMergeOptions& opts,
                             bool hasBaseDoc,
                             bool isMultiDocRoot);

QString formatItemsSummary(const QVector<Node>& items);

} // namespace merge_detail
} // namespace semantic

#endif // BFC_STRUCTURED_MERGE_INTERNAL_H
