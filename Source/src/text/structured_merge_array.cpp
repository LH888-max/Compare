#include "structured_merge_internal.h"
#include "i18n.h"

#include <QHash>
#include <QSet>

#include <algorithm>
#include <vector>

namespace semantic {
namespace merge_detail {

namespace {

QString detectArrayObjectKeyField(const Node* base,
                                  const Node* left,
                                  const Node* right,
                                  bool isMultiDocRoot)
{
    if (isMultiDocRoot) {
        auto checkMultiDoc = [](const Node* arr) -> bool {
            if (!arr || arr->kind != Node::Array) return true;
            QSet<QString> seen;
            for (const Node& item : arr->children) {
                const QString k = yamlDocMatchKey(item);
                if (k.isEmpty() || seen.contains(k)) return false;
                seen.insert(k);
            }
            return true;
        };
        const int totalItems = (base ? base->children.size() : 0)
            + (left ? left->children.size() : 0)
            + (right ? right->children.size() : 0);
        if (totalItems > 0 && checkMultiDoc(base) && checkMultiDoc(left) && checkMultiDoc(right)) {
            return QStringLiteral("#yaml_doc_key");
        }
    }

    static const QStringList kCandidates = {
        QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("key"),
        QStringLiteral("code"), QStringLiteral("uid"), QStringLiteral("slug"),
        QStringLiteral("path"), QStringLiteral("host")
    };

    const int totalItems = (base ? base->children.size() : 0)
        + (left ? left->children.size() : 0)
        + (right ? right->children.size() : 0);
    if (totalItems == 0) return QString();

    auto allObjects = [](const Node* arr) -> bool {
        if (!arr) return true;
        if (arr->kind != Node::Array) return false;
        for (const Node& item : arr->children) {
            if (item.kind != Node::Object) return false;
        }
        return true;
    };
    if (!allObjects(base) || !allObjects(left) || !allObjects(right)) return QString();

    auto checkUnique = [](const Node* arr, const QString& field) -> bool {
        if (!arr) return true;
        QSet<QString> seen;
        for (const Node& item : arr->children) {
            const QString val = extractObjectMatchKey(item, field, false);
            if (val.isEmpty() || seen.contains(val)) return false;
            seen.insert(val);
        }
        return true;
    };

    for (const QString& cand : kCandidates) {
        if (checkUnique(base, cand) && checkUnique(left, cand) && checkUnique(right, cand)) {
            return cand;
        }
    }
    return QString();
}

// Compute LCS matching index pairs between baseList and sideList (O(N*M) bounded for reasonable arrays)
QVector<QPair<int, int>> computeLcsPairs(const QVector<QString>& baseFp,
                                         const QVector<QString>& sideFp)
{
    const int n = baseFp.size();
    const int m = sideFp.size();
    if (n == 0 || m == 0) return {};

    // Guard against huge quadratic arrays: greedy prefix/suffix + positional fallback
    if (static_cast<qint64>(n) * static_cast<qint64>(m) > 400000) {
        QVector<QPair<int, int>> pairs;
        int prefix = 0;
        while (prefix < n && prefix < m && baseFp.at(prefix) == sideFp.at(prefix)) {
            pairs.append({prefix, prefix});
            ++prefix;
        }
        int suffix = 0;
        while (prefix + suffix < n && prefix + suffix < m
               && baseFp.at(n - 1 - suffix) == sideFp.at(m - 1 - suffix)) {
            ++suffix;
        }
        for (int s = suffix - 1; s >= 0; --s) {
            pairs.append({n - 1 - s, m - 1 - s});
        }
        return pairs;
    }

    const int cols = m + 1;
    std::vector<int> dp(static_cast<size_t>(n + 1) * static_cast<size_t>(cols), 0);
    for (int i = n - 1; i >= 0; --i) {
        for (int j = m - 1; j >= 0; --j) {
            if (baseFp.at(i) == sideFp.at(j)) {
                dp[static_cast<size_t>(i) * cols + j] = dp[static_cast<size_t>(i + 1) * cols + (j + 1)] + 1;
            } else {
                const int down = dp[static_cast<size_t>(i + 1) * cols + j];
                const int right = dp[static_cast<size_t>(i) * cols + (j + 1)];
                dp[static_cast<size_t>(i) * cols + j] = (down >= right) ? down : right;
            }
        }
    }

    QVector<QPair<int, int>> pairs;
    int i = 0;
    int j = 0;
    while (i < n && j < m) {
        if (baseFp.at(i) == sideFp.at(j)) {
            pairs.append({i, j});
            ++i;
            ++j;
        } else if (dp[static_cast<size_t>(i + 1) * cols + j] >= dp[static_cast<size_t>(i) * cols + (j + 1)]) {
            ++i;
        } else {
            ++j;
        }
    }
    return pairs;
}

bool itemSliceEqual(const QVector<Node>& a,
                    const QVector<Node>& b,
                    const StructuredMergeOptions& opts)
{
    if (a.size() != b.size()) return false;
    for (int i = 0; i < a.size(); ++i) {
        if (!nodesSemanticallyEqual(a.at(i), b.at(i), opts.ignoreXmlComments, opts.caseInsensitiveKeys)) {
            return false;
        }
    }
    return true;
}

QVector<Node> sliceNodes(const QVector<Node>& vec, int start, int end)
{
    QVector<Node> out;
    if (end <= start) return out;
    out.reserve(end - start);
    for (int i = start; i < end; ++i) {
        out.append(vec.at(i));
    }
    return out;
}

MergeNode makeArraySliceNode(const QVector<Node>& baseItems,
                             const QVector<Node>& leftItems,
                             const QVector<Node>& rightItems,
                             const QString& key,
                             const QString& path,
                             const StructuredMergeOptions& opts,
                             bool hasBaseDoc)
{
    MergeNode mn;
    mn.key = key;
    mn.path = path;
    mn.isArraySlice = true;
    mn.baseItems = baseItems;
    mn.leftItems = leftItems;
    mn.rightItems = rightItems;
    mn.hasBase = hasBaseDoc && !baseItems.isEmpty();
    mn.hasLeft = !leftItems.isEmpty();
    mn.hasRight = !rightItems.isEmpty();
    mn.baseSummary = formatItemsSummary(baseItems);
    mn.leftSummary = formatItemsSummary(leftItems);
    mn.rightSummary = formatItemsSummary(rightItems);
    mn.displayType = i18n::tr("数组区间");

    const bool lrEq = itemSliceEqual(leftItems, rightItems, opts);
    const bool blEq = hasBaseDoc && itemSliceEqual(baseItems, leftItems, opts);
    const bool brEq = hasBaseDoc && itemSliceEqual(baseItems, rightItems, opts);

    if (lrEq) {
        mn.status = (!hasBaseDoc || blEq) ? MergeNodeStatus::Unchanged : MergeNodeStatus::AutoBothSame;
        mn.choice = MergeChoice::Auto;
        mn.isDeletedInOutput = leftItems.isEmpty();
        mn.mergedSummary = mn.leftSummary;
        mn.ownChange = (mn.status != MergeNodeStatus::Unchanged);
        return mn;
    }
    if (blEq) {
        mn.status = MergeNodeStatus::AutoRight;
        mn.choice = MergeChoice::Right;
        mn.isDeletedInOutput = rightItems.isEmpty();
        mn.mergedSummary = mn.rightSummary;
        mn.ownChange = true;
        return mn;
    }
    if (brEq) {
        mn.status = MergeNodeStatus::AutoLeft;
        mn.choice = MergeChoice::Left;
        mn.isDeletedInOutput = leftItems.isEmpty();
        mn.mergedSummary = mn.leftSummary;
        mn.ownChange = true;
        return mn;
    }

    mn.status = MergeNodeStatus::Conflict;
    mn.choice = MergeChoice::Left;
    mn.isDeletedInOutput = leftItems.isEmpty();
    mn.mergedSummary = mn.leftSummary;
    mn.ownChange = true;
    if (baseItems.isEmpty()) {
        mn.conflictReason = i18n::tr("左右双方在相同数组位置各自新增了不同元素");
    } else if (leftItems.isEmpty() || rightItems.isEmpty()) {
        mn.conflictReason = i18n::tr("一侧删除了数组元素，另一侧修改了同一区间");
    } else {
        mn.conflictReason = i18n::tr("左右双方均修改了同一数组区间");
    }
    return mn;
}

MergeNode mergeKeyedArray(const Node* base,
                          const Node* left,
                          const Node* right,
                          const QString& keyField,
                          const QString& key,
                          const QString& path,
                          const StructuredMergeOptions& opts,
                          bool hasBaseDoc,
                          bool isMultiDocRoot)
{
    MergeNode out;
    out.key = key;
    out.path = path;
    out.isContainer = true;
    out.containerKind = Node::Array;
    out.displayType = isMultiDocRoot ? i18n::tr("YAML 文档流") : i18n::tr("对象数组");
    out.hasBase = (base != nullptr);
    out.hasLeft = (left != nullptr);
    out.hasRight = (right != nullptr);
    if (base) out.baseSummary = formatNodeSummary(*base);
    if (left) out.leftSummary = formatNodeSummary(*left);
    if (right) out.rightSummary = formatNodeSummary(*right);

    QHash<QString, const Node*> bMap, lMap, rMap;
    QVector<QString> keyOrder;
    QSet<QString> seen;

    auto registerSide = [&](const Node* arr, QHash<QString, const Node*>& map) {
        if (!arr) return;
        for (const Node& item : arr->children) {
            const QString k = extractObjectMatchKey(item, keyField, isMultiDocRoot);
            map.insert(k, &item);
            if (!seen.contains(k)) {
                seen.insert(k);
                keyOrder.append(k);
            }
        }
    };
    registerSide(base, bMap);
    registerSide(left, lMap);
    registerSide(right, rMap);

    out.children.reserve(keyOrder.size());
    for (int i = 0; i < keyOrder.size(); ++i) {
        const QString& itemKey = keyOrder.at(i);
        const Node* bNode = bMap.value(itemKey, nullptr);
        const Node* lNode = lMap.value(itemKey, nullptr);
        const Node* rNode = rMap.value(itemKey, nullptr);
        const QString childKey = isMultiDocRoot
            ? i18n::tr("文档 %1 · %2").arg(i + 1).arg(itemKey)
            : QStringLiteral("[%1=%2]").arg(keyField, itemKey);
        const QString childPath = isMultiDocRoot
            ? QStringLiteral("$[doc:%1]").arg(itemKey)
            : QStringLiteral("%1[%2='%3']").arg(path, keyField, itemKey);
        out.children.append(mergeNodeThreeWay(bNode, lNode, rNode, childKey, childPath, opts, hasBaseDoc, false));
    }
    return out;
}

} // namespace

QString extractObjectMatchKey(const Node& node, const QString& fieldName, bool multiDocYaml)
{
    if (multiDocYaml && fieldName == QLatin1String("#yaml_doc_key")) {
        return yamlDocMatchKey(node);
    }
    if (node.kind != Node::Object) return QString();
    for (const auto& kv : node.entries) {
        if (kv.first == fieldName) {
            if (kv.second.kind == Node::String || kv.second.kind == Node::Number) {
                return kv.second.textVal.trimmed();
            }
        }
    }
    return QString();
}

QString formatItemsSummary(const QVector<Node>& items)
{
    if (items.isEmpty()) return i18n::tr("（已删除 / 空）");
    if (items.size() == 1) return formatNodeSummary(items.first());
    QStringList parts;
    const int limit = qMin(items.size(), 3);
    for (int i = 0; i < limit; ++i) {
        parts.append(formatNodeSummary(items.at(i)));
    }
    QString s = parts.join(QStringLiteral(", "));
    if (items.size() > limit) s += i18n::tr(" 等 %1 项").arg(items.size());
    return s;
}

MergeNode mergeArrayThreeWay(const Node* base,
                             const Node* left,
                             const Node* right,
                             const QString& key,
                             const QString& path,
                             const StructuredMergeOptions& opts,
                             bool hasBaseDoc,
                             bool isMultiDocRoot)
{
    if (opts.smartArrayMatching) {
        const QString keyField = detectArrayObjectKeyField(base, left, right, isMultiDocRoot);
        if (!keyField.isEmpty()) {
            return mergeKeyedArray(base, left, right, keyField, key, path, opts, hasBaseDoc, isMultiDocRoot);
        }
    }

    MergeNode out;
    out.key = key;
    out.path = path;
    out.isContainer = true;
    out.containerKind = Node::Array;
    out.displayType = isMultiDocRoot ? i18n::tr("YAML 文档流") : i18n::tr("数组");
    out.hasBase = (base != nullptr);
    out.hasLeft = (left != nullptr);
    out.hasRight = (right != nullptr);
    if (base) out.baseSummary = formatNodeSummary(*base);
    if (left) out.leftSummary = formatNodeSummary(*left);
    if (right) out.rightSummary = formatNodeSummary(*right);

    const QVector<Node> emptyVec;
    const QVector<Node>& bArr = base ? base->children : emptyVec;
    const QVector<Node>& lArr = left ? left->children : emptyVec;
    const QVector<Node>& rArr = right ? right->children : emptyVec;

    if (!hasBaseDoc) {
        // Two-way array comparison by position
        const int maxN = qMax(lArr.size(), rArr.size());
        out.children.reserve(maxN);
        for (int i = 0; i < maxN; ++i) {
            const Node* lItem = (i < lArr.size()) ? &lArr.at(i) : nullptr;
            const Node* rItem = (i < rArr.size()) ? &rArr.at(i) : nullptr;
            const QString ck = isMultiDocRoot ? i18n::tr("文档 %1").arg(i + 1) : QStringLiteral("[%1]").arg(i);
            const QString cp = formatJsonPathIndex(path, i);
            out.children.append(mergeNodeThreeWay(nullptr, lItem, rItem, ck, cp, opts, false, false));
        }
        return out;
    }

    // Build semantic fingerprints for LCS 3-way alignment
    QVector<QString> bFp, lFp, rFp;
    bFp.reserve(bArr.size());
    lFp.reserve(lArr.size());
    rFp.reserve(rArr.size());
    for (const Node& n : bArr) bFp.append(nodeFingerprint(n, opts.ignoreXmlComments, opts.caseInsensitiveKeys));
    for (const Node& n : lArr) lFp.append(nodeFingerprint(n, opts.ignoreXmlComments, opts.caseInsensitiveKeys));
    for (const Node& n : rArr) rFp.append(nodeFingerprint(n, opts.ignoreXmlComments, opts.caseInsensitiveKeys));

    const auto lcsL = computeLcsPairs(bFp, lFp);
    const auto lcsR = computeLcsPairs(bFp, rFp);

    QHash<int, int> bToL, bToR;
    for (const auto& p : lcsL) bToL.insert(p.first, p.second);
    for (const auto& p : lcsR) bToR.insert(p.first, p.second);

    struct SyncAnchor { int b; int l; int r; };
    QVector<SyncAnchor> anchors;
    for (int bi = 0; bi < bArr.size(); ++bi) {
        if (bToL.contains(bi) && bToR.contains(bi)) {
            anchors.append({bi, bToL.value(bi), bToR.value(bi)});
        }
    }
    anchors.append({static_cast<int>(bArr.size()),
                    static_cast<int>(lArr.size()),
                    static_cast<int>(rArr.size())});

    int curB = 0;
    int curL = 0;
    int curR = 0;
    int outSeq = 0;

    auto appendGap = [&](int endB, int endL, int endR) {
        const int lenB = endB - curB;
        const int lenL = endL - curL;
        const int lenR = endR - curR;
        if (lenB == 0 && lenL == 0 && lenR == 0) return;

        // If 1:1:1 object/element replacement, recurse into field-level 3-way merge!
        if (lenB == 1 && lenL == 1 && lenR == 1) {
            const QString ck = isMultiDocRoot ? i18n::tr("文档 %1").arg(outSeq + 1) : QStringLiteral("[%1]").arg(outSeq);
            const QString cp = formatJsonPathIndex(path, outSeq);
            out.children.append(mergeNodeThreeWay(&bArr.at(curB), &lArr.at(curL), &rArr.at(curR),
                                                  ck, cp, opts, true, false));
            ++outSeq;
            return;
        }
        // Single-side pure insertions or deletions when lengths allow clear item-by-item display
        const QVector<Node> bs = sliceNodes(bArr, curB, endB);
        const QVector<Node> ls = sliceNodes(lArr, curL, endL);
        const QVector<Node> rs = sliceNodes(rArr, curR, endR);
        const bool blEq = itemSliceEqual(bs, ls, opts);
        const bool brEq = itemSliceEqual(bs, rs, opts);
        const bool lrEq = itemSliceEqual(ls, rs, opts);

        if (blEq && !brEq && lenB == 0) {
            // Pure right insertion
            for (int i = 0; i < rs.size(); ++i) {
                const QString ck = isMultiDocRoot ? i18n::tr("文档 %1").arg(outSeq + 1) : QStringLiteral("[%1]").arg(outSeq);
                const QString cp = formatJsonPathIndex(path, outSeq);
                out.children.append(mergeNodeThreeWay(nullptr, nullptr, &rs.at(i), ck, cp, opts, true, false));
                ++outSeq;
            }
            return;
        }
        if (brEq && !blEq && lenB == 0) {
            // Pure left insertion
            for (int i = 0; i < ls.size(); ++i) {
                const QString ck = isMultiDocRoot ? i18n::tr("文档 %1").arg(outSeq + 1) : QStringLiteral("[%1]").arg(outSeq);
                const QString cp = formatJsonPathIndex(path, outSeq);
                out.children.append(mergeNodeThreeWay(nullptr, &ls.at(i), nullptr, ck, cp, opts, true, false));
                ++outSeq;
            }
            return;
        }
        if (lrEq && lenB == 0) {
            for (int i = 0; i < ls.size(); ++i) {
                const QString ck = isMultiDocRoot ? i18n::tr("文档 %1").arg(outSeq + 1) : QStringLiteral("[%1]").arg(outSeq);
                const QString cp = formatJsonPathIndex(path, outSeq);
                out.children.append(mergeNodeThreeWay(nullptr, &ls.at(i), &rs.at(i), ck, cp, opts, true, false));
                ++outSeq;
            }
            return;
        }

        const QString ck = isMultiDocRoot ? i18n::tr("文档区间 %1").arg(outSeq + 1) : QStringLiteral("[%1]").arg(outSeq);
        const QString cp = formatJsonPathIndex(path, outSeq);
        out.children.append(makeArraySliceNode(bs, ls, rs, ck, cp, opts, true));
        ++outSeq;
    };

    for (const SyncAnchor& anc : anchors) {
        appendGap(anc.b, anc.l, anc.r);
        if (anc.b < bArr.size()) {
            const QString ck = isMultiDocRoot
                ? yamlDocNodeDisplayKey(bArr.at(anc.b), outSeq)
                : QStringLiteral("[%1]").arg(outSeq);
            const QString cp = formatJsonPathIndex(path, outSeq);
            out.children.append(mergeNodeThreeWay(&bArr.at(anc.b), &lArr.at(anc.l), &rArr.at(anc.r),
                                                  ck, cp, opts, true, false));
            ++outSeq;
        }
        curB = anc.b + 1;
        curL = anc.l + 1;
        curR = anc.r + 1;
    }

    return out;
}

} // namespace merge_detail
} // namespace semantic
