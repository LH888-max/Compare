#include "structured_merge_internal.h"
#include "i18n.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>

#include <algorithm>

namespace semantic {

namespace merge_detail {

QString normMergeKey(const QString& key, bool ci)
{
    return ci ? key.toLower() : key;
}

namespace {

void appendNodeFingerprint(const Node& node, bool ignoreXmlComments, bool ci, QString* out)
{
    out->append(QString::number(static_cast<int>(node.kind)));
    out->append(QLatin1Char(':'));
    switch (node.kind) {
    case Node::Null:
        out->append(QLatin1String("null;"));
        return;
    case Node::Bool:
        out->append(node.boolVal ? QLatin1String("true;") : QLatin1String("false;"));
        return;
    case Node::Number:
    case Node::String:
    case Node::XmlText:
    case Node::XmlCData:
    case Node::XmlComment:
    case Node::XmlDtd:
        out->append(QString::number(node.textVal.size()));
        out->append(QLatin1Char('#'));
        out->append(node.textVal);
        out->append(QLatin1Char(';'));
        return;
    case Node::XmlPI:
        out->append(node.key);
        out->append(QLatin1Char('='));
        out->append(node.textVal);
        out->append(QLatin1Char(';'));
        return;
    case Node::Array:
        out->append(QLatin1Char('['));
        for (const Node& ch : node.children) {
            appendNodeFingerprint(ch, ignoreXmlComments, ci, out);
        }
        out->append(QLatin1String("];"));
        return;
    case Node::Object: {
        QVector<int> order;
        order.reserve(node.entries.size());
        QHash<QString, int> lastIdx;
        for (int i = 0; i < node.entries.size(); ++i) {
            lastIdx.insert(normMergeKey(node.entries.at(i).first, ci), i);
        }
        for (auto it = lastIdx.cbegin(); it != lastIdx.cend(); ++it) order.append(it.value());
        std::sort(order.begin(), order.end(), [&](int a, int b) {
            return normMergeKey(node.entries.at(a).first, ci) < normMergeKey(node.entries.at(b).first, ci);
        });
        out->append(QLatin1Char('{'));
        for (int idx : order) {
            const QString k = normMergeKey(node.entries.at(idx).first, ci);
            out->append(QString::number(k.size()));
            out->append(QLatin1Char('#'));
            out->append(k);
            out->append(QLatin1Char('='));
            appendNodeFingerprint(node.entries.at(idx).second, ignoreXmlComments, ci, out);
        }
        out->append(QLatin1String("};"));
        return;
    }
    case Node::XmlElement: {
        out->append(QLatin1Char('<'));
        out->append(node.key);
        auto attrs = node.xmlAttrs;
        std::sort(attrs.begin(), attrs.end());
        for (const auto& a : attrs) {
            out->append(QLatin1Char('@'));
            out->append(a.first);
            out->append(QLatin1Char('='));
            out->append(a.second);
            out->append(QLatin1Char(';'));
        }
        out->append(QLatin1Char('>'));
        for (const Node& ch : node.children) {
            if (ignoreXmlComments && ch.kind == Node::XmlComment) continue;
            appendNodeFingerprint(ch, ignoreXmlComments, ci, out);
        }
        out->append(QLatin1String("</>;"));
        return;
    }
    }
}

QString xmlAttrVal(const Node& elem, const QString& attrName)
{
    for (const auto& a : elem.xmlAttrs) {
        if (a.first == attrName) return a.second;
    }
    return QString();
}

QString detectXmlTagKeyAttr3Way(const QVector<const Node*>& bList,
                                const QVector<const Node*>& lList,
                                const QVector<const Node*>& rList)
{
    static const QStringList kCandidates = {
        QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("key"),
        QStringLiteral("type"), QStringLiteral("code"), QStringLiteral("Include")
    };
    if (bList.isEmpty() && lList.isEmpty() && rList.isEmpty()) return QString();
    auto checkUnique = [](const QVector<const Node*>& list, const QString& attr) -> bool {
        QSet<QString> seen;
        for (const Node* n : list) {
            const QString v = xmlAttrVal(*n, attr);
            if (v.isEmpty() || seen.contains(v)) return false;
            seen.insert(v);
        }
        return true;
    };
    for (const QString& cand : kCandidates) {
        if (checkUnique(bList, cand) && checkUnique(lList, cand) && checkUnique(rList, cand)) {
            return cand;
        }
    }
    return QString();
}

MergeNode mergeXmlAttrThreeWay(const QString& attrName,
                               const QString* bVal,
                               const QString* lVal,
                               const QString* rVal,
                               const QString& parentPath,
                               bool hasBaseDoc)
{
    MergeNode mn;
    mn.isXmlAttr = true;
    mn.key = QLatin1Char('@') + attrName;
    mn.path = (parentPath == QLatin1String("/") ? QString() : parentPath) + QStringLiteral("/@") + attrName;
    mn.displayType = i18n::tr("属性");
    mn.hasBase = hasBaseDoc && (bVal != nullptr);
    mn.hasLeft = (lVal != nullptr);
    mn.hasRight = (rVal != nullptr);
    if (bVal) { mn.baseAttrVal = *bVal; mn.baseSummary = *bVal; }
    if (lVal) { mn.leftAttrVal = *lVal; mn.leftSummary = *lVal; }
    if (rVal) { mn.rightAttrVal = *rVal; mn.rightSummary = *rVal; }

    const bool lrEq = (lVal == nullptr && rVal == nullptr) || (lVal && rVal && *lVal == *rVal);
    const bool blEq = hasBaseDoc && ((bVal == nullptr && lVal == nullptr) || (bVal && lVal && *bVal == *lVal));
    const bool brEq = hasBaseDoc && ((bVal == nullptr && rVal == nullptr) || (bVal && rVal && *bVal == *rVal));

    if (lrEq) {
        mn.status = (!hasBaseDoc || blEq) ? MergeNodeStatus::Unchanged : MergeNodeStatus::AutoBothSame;
        mn.choice = MergeChoice::Auto;
        mn.isDeletedInOutput = (lVal == nullptr);
        if (lVal) { mn.mergedAttrVal = *lVal; mn.mergedSummary = *lVal; }
        else { mn.mergedSummary = i18n::tr("（已删除）"); }
        mn.ownChange = (mn.status != MergeNodeStatus::Unchanged);
        return mn;
    }
    if (blEq) {
        mn.status = MergeNodeStatus::AutoRight;
        mn.choice = MergeChoice::Right;
        mn.isDeletedInOutput = (rVal == nullptr);
        if (rVal) { mn.mergedAttrVal = *rVal; mn.mergedSummary = *rVal; }
        else { mn.mergedSummary = i18n::tr("（已删除）"); }
        mn.ownChange = true;
        return mn;
    }
    if (brEq) {
        mn.status = MergeNodeStatus::AutoLeft;
        mn.choice = MergeChoice::Left;
        mn.isDeletedInOutput = (lVal == nullptr);
        if (lVal) { mn.mergedAttrVal = *lVal; mn.mergedSummary = *lVal; }
        else { mn.mergedSummary = i18n::tr("（已删除）"); }
        mn.ownChange = true;
        return mn;
    }

    mn.status = MergeNodeStatus::Conflict;
    mn.choice = MergeChoice::Left;
    mn.isDeletedInOutput = (lVal == nullptr);
    if (lVal) { mn.mergedAttrVal = *lVal; mn.mergedSummary = *lVal; }
    else { mn.mergedSummary = i18n::tr("（已删除）"); }
    mn.ownChange = true;
    if (!lVal || !rVal) mn.conflictReason = i18n::tr("一侧删除了该属性，另一侧修改了该属性");
    else if (!bVal) mn.conflictReason = i18n::tr("左右双方新增同名属性但值不同");
    else mn.conflictReason = i18n::tr("左右双方均修改了该属性的值");
    return mn;
}

MergeNode mergeObjectThreeWay(const Node* base,
                              const Node* left,
                              const Node* right,
                              const QString& key,
                              const QString& path,
                              const StructuredMergeOptions& opts,
                              bool hasBaseDoc)
{
    MergeNode out;
    out.key = key;
    out.path = path;
    out.isContainer = true;
    out.containerKind = Node::Object;
    out.displayType = i18n::tr("对象");
    out.hasBase = (base != nullptr);
    out.hasLeft = (left != nullptr);
    out.hasRight = (right != nullptr);
    if (base) out.baseSummary = formatNodeSummary(*base);
    if (left) out.leftSummary = formatNodeSummary(*left);
    if (right) out.rightSummary = formatNodeSummary(*right);

    QHash<QString, const Node*> bMap, lMap, rMap;
    QHash<QString, QString> displayKey;
    QVector<QString> keyOrder;
    QSet<QString> seen;

    auto registerEntries = [&](const Node* obj, QHash<QString, const Node*>& map) {
        if (!obj) return;
        for (const auto& kv : obj->entries) {
            const QString nk = normMergeKey(kv.first, opts.caseInsensitiveKeys);
            map.insert(nk, &kv.second);
            if (!seen.contains(nk)) {
                seen.insert(nk);
                keyOrder.append(nk);
                displayKey.insert(nk, kv.first);
            }
        }
    };
    // Preserve readable base -> left -> right key order (completely key-order independent semantically)
    registerEntries(base, bMap);
    registerEntries(left, lMap);
    registerEntries(right, rMap);

    out.children.reserve(keyOrder.size());
    for (const QString& nk : keyOrder) {
        const QString& dk = displayKey.value(nk);
        const QString cp = formatJsonPathChild(path, dk);
        out.children.append(mergeNodeThreeWay(
            bMap.value(nk, nullptr), lMap.value(nk, nullptr), rMap.value(nk, nullptr),
            dk, cp, opts, hasBaseDoc, false));
    }
    return out;
}

MergeNode mergeXmlElementThreeWay(const Node* base,
                                  const Node* left,
                                  const Node* right,
                                  const QString& key,
                                  const QString& path,
                                  const StructuredMergeOptions& opts,
                                  bool hasBaseDoc)
{
    const QString tag = left ? left->key : (right ? right->key : (base ? base->key : key));
    MergeNode out;
    out.key = key;
    out.path = path;
    out.isContainer = true;
    out.containerKind = Node::XmlElement;
    out.xmlTag = tag;
    out.displayType = i18n::tr("元素");
    out.hasBase = (base != nullptr);
    out.hasLeft = (left != nullptr);
    out.hasRight = (right != nullptr);
    if (base) out.baseSummary = formatNodeSummary(*base);
    if (left) out.leftSummary = formatNodeSummary(*left);
    if (right) out.rightSummary = formatNodeSummary(*right);

    // Union namespace declarations
    QHash<QString, QString> nsMap;
    if (base) for (const auto& p : base->xmlNsDecls) nsMap.insert(p.first, p.second);
    if (left) for (const auto& p : left->xmlNsDecls) nsMap.insert(p.first, p.second);
    if (right) for (const auto& p : right->xmlNsDecls) nsMap.insert(p.first, p.second);
    for (auto it = nsMap.cbegin(); it != nsMap.cend(); ++it) {
        out.mergedXmlNsDecls.append({it.key(), it.value()});
    }
    std::sort(out.mergedXmlNsDecls.begin(), out.mergedXmlNsDecls.end());

    // 1. Attributes (order-independent)
    QHash<QString, QString> bAttrs, lAttrs, rAttrs;
    QSet<QString> allAttrSet;
    if (base) for (const auto& a : base->xmlAttrs) { bAttrs.insert(a.first, a.second); allAttrSet.insert(a.first); }
    if (left) for (const auto& a : left->xmlAttrs) { lAttrs.insert(a.first, a.second); allAttrSet.insert(a.first); }
    if (right) for (const auto& a : right->xmlAttrs) { rAttrs.insert(a.first, a.second); allAttrSet.insert(a.first); }
    QStringList allAttrs = allAttrSet.values();
    std::sort(allAttrs.begin(), allAttrs.end());
    for (const QString& attr : allAttrs) {
        const QString* bv = bAttrs.contains(attr) ? &bAttrs[attr] : nullptr;
        const QString* lv = lAttrs.contains(attr) ? &lAttrs[attr] : nullptr;
        const QString* rv = rAttrs.contains(attr) ? &rAttrs[attr] : nullptr;
        out.children.append(mergeXmlAttrThreeWay(attr, bv, lv, rv, path, hasBaseDoc));
    }

    // 2. Group child nodes
    QVector<QString> tagOrder;
    QHash<QString, QVector<const Node*>> bByTag, lByTag, rByTag;
    QVector<const Node*> bText, lText, rText;
    QVector<const Node*> bComments, lComments, rComments;
    QVector<const Node*> bPis, lPis, rPis;
    QVector<const Node*> bDtds, lDtds, rDtds;

    auto collectChildren = [&](const Node* elem,
                               QHash<QString, QVector<const Node*>>& byTag,
                               QVector<const Node*>& txt,
                               QVector<const Node*>& cm,
                               QVector<const Node*>& pi,
                               QVector<const Node*>& dtd) {
        if (!elem) return;
        for (const Node& ch : elem->children) {
            if (opts.ignoreXmlComments && ch.kind == Node::XmlComment) continue;
            if (ch.kind == Node::XmlElement) {
                if (!bByTag.contains(ch.key) && !lByTag.contains(ch.key) && !rByTag.contains(ch.key)) {
                    tagOrder.append(ch.key);
                }
                byTag[ch.key].append(&ch);
            } else if (ch.kind == Node::XmlText || ch.kind == Node::XmlCData) {
                txt.append(&ch);
            } else if (ch.kind == Node::XmlComment) {
                cm.append(&ch);
            } else if (ch.kind == Node::XmlPI) {
                pi.append(&ch);
            } else if (ch.kind == Node::XmlDtd) {
                dtd.append(&ch);
            }
        }
    };
    collectChildren(base, bByTag, bText, bComments, bPis, bDtds);
    collectChildren(left, lByTag, lText, lComments, lPis, lDtds);
    collectChildren(right, rByTag, rText, rComments, rPis, rDtds);

    auto mergeMisc = [&](const QVector<const Node*>& bl,
                         const QVector<const Node*>& ll,
                         const QVector<const Node*>& rl,
                         const QString& lbl,
                         const QString& suffix) {
        const int maxN = qMax(bl.size(), qMax(ll.size(), rl.size()));
        for (int i = 0; i < maxN; ++i) {
            const Node* bn = (i < bl.size()) ? bl.at(i) : nullptr;
            const Node* ln = (i < ll.size()) ? ll.at(i) : nullptr;
            const Node* rn = (i < rl.size()) ? rl.at(i) : nullptr;
            const QString cp = (path == QLatin1String("/") ? QString() : path) + suffix
                + (maxN > 1 ? QStringLiteral("[%1]").arg(i + 1) : QString());
            out.children.append(mergeNodeThreeWay(bn, ln, rn, lbl, cp, opts, hasBaseDoc, false));
        }
    };
    mergeMisc(bDtds, lDtds, rDtds, QStringLiteral("#dtd"), QStringLiteral("/#dtd"));
    mergeMisc(bPis, lPis, rPis, QStringLiteral("#pi"), QStringLiteral("/processing-instruction()"));
    mergeMisc(bComments, lComments, rComments, QStringLiteral("#comment"), QStringLiteral("/comment()"));
    mergeMisc(bText, lText, rText, QStringLiteral("#text"), QStringLiteral("/text()"));

    // 3. Merge child elements by tag (keyed attribute matching or positional)
    for (const QString& childTag : tagOrder) {
        const auto bl = bByTag.value(childTag);
        const auto ll = lByTag.value(childTag);
        const auto rl = rByTag.value(childTag);
        const QString keyAttr = detectXmlTagKeyAttr3Way(bl, ll, rl);
        const QString baseSeg = (path == QLatin1String("/"))
            ? (QLatin1Char('/') + childTag)
            : (path + QLatin1Char('/') + childTag);
        if (!keyAttr.isEmpty()) {
            QHash<QString, const Node*> bk, lk, rk;
            QVector<QString> kOrder;
            QSet<QString> seen;
            auto reg = [&](const QVector<const Node*>& list, QHash<QString, const Node*>& map) {
                for (const Node* n : list) {
                    const QString kv = xmlAttrVal(*n, keyAttr);
                    map.insert(kv, n);
                    if (!seen.contains(kv)) { seen.insert(kv); kOrder.append(kv); }
                }
            };
            reg(bl, bk);
            reg(ll, lk);
            reg(rl, rk);
            for (const QString& kv : kOrder) {
                const QString lbl = QStringLiteral("%1[@%2='%3']").arg(childTag, keyAttr, kv);
                const QString cp = QStringLiteral("%1[@%2='%3']").arg(baseSeg, keyAttr, kv);
                out.children.append(mergeNodeThreeWay(
                    bk.value(kv, nullptr), lk.value(kv, nullptr), rk.value(kv, nullptr),
                    lbl, cp, opts, hasBaseDoc, false));
            }
        } else {
            const int maxN = qMax(bl.size(), qMax(ll.size(), rl.size()));
            for (int i = 0; i < maxN; ++i) {
                const Node* bn = (i < bl.size()) ? bl.at(i) : nullptr;
                const Node* ln = (i < ll.size()) ? ll.at(i) : nullptr;
                const Node* rn = (i < rl.size()) ? rl.at(i) : nullptr;
                const QString lbl = maxN > 1 ? QStringLiteral("%1[%2]").arg(childTag).arg(i + 1) : childTag;
                const QString cp = maxN > 1 ? QStringLiteral("%1[%2]").arg(baseSeg).arg(i + 1) : baseSeg;
                out.children.append(mergeNodeThreeWay(bn, ln, rn, lbl, cp, opts, hasBaseDoc, false));
            }
        }
    }
    return out;
}

} // namespace

QString nodeFingerprint(const Node& node, bool ignoreXmlComments, bool ci)
{
    QString out;
    out.reserve(128);
    appendNodeFingerprint(node, ignoreXmlComments, ci, &out);
    return out;
}

MergeNode makeSingleSideLeaf(const Node* base,
                             const Node* left,
                             const Node* right,
                             const QString& key,
                             const QString& path,
                             const StructuredMergeOptions& opts,
                             bool hasBaseDoc)
{
    MergeNode mn;
    mn.key = key;
    mn.path = path;
    mn.hasBase = hasBaseDoc && (base != nullptr);
    mn.hasLeft = (left != nullptr);
    mn.hasRight = (right != nullptr);
    if (base) { mn.baseNode = *base; mn.baseSummary = formatNodeSummary(*base); }
    if (left) { mn.leftNode = *left; mn.leftSummary = formatNodeSummary(*left); }
    if (right) { mn.rightNode = *right; mn.rightSummary = formatNodeSummary(*right); }

    const Node* sample = left ? left : (right ? right : base);
    mn.displayType = sample ? nodeTypeLabel(*sample) : i18n::tr("空值");

    auto eqPtr = [&](const Node* a, const Node* b) -> bool {
        if (!a && !b) return true;
        if (!a || !b) return false;
        return nodesSemanticallyEqual(*a, *b, opts.ignoreXmlComments, opts.caseInsensitiveKeys);
    };

    const bool lrEq = eqPtr(left, right);
    const bool blEq = hasBaseDoc && eqPtr(base, left);
    const bool brEq = hasBaseDoc && eqPtr(base, right);

    if (lrEq) {
        mn.status = (!hasBaseDoc || blEq) ? MergeNodeStatus::Unchanged : MergeNodeStatus::AutoBothSame;
        mn.choice = MergeChoice::Auto;
        mn.isDeletedInOutput = (left == nullptr);
        if (left) { mn.mergedNode = *left; mn.mergedSummary = mn.leftSummary; }
        else { mn.mergedSummary = i18n::tr("（已删除）"); }
        mn.ownChange = (mn.status != MergeNodeStatus::Unchanged);
        return mn;
    }
    if (blEq) {
        mn.status = MergeNodeStatus::AutoRight;
        mn.choice = MergeChoice::Right;
        mn.isDeletedInOutput = (right == nullptr);
        if (right) { mn.mergedNode = *right; mn.mergedSummary = mn.rightSummary; }
        else { mn.mergedSummary = i18n::tr("（已删除）"); }
        mn.ownChange = true;
        return mn;
    }
    if (brEq) {
        mn.status = MergeNodeStatus::AutoLeft;
        mn.choice = MergeChoice::Left;
        mn.isDeletedInOutput = (left == nullptr);
        if (left) { mn.mergedNode = *left; mn.mergedSummary = mn.leftSummary; }
        else { mn.mergedSummary = i18n::tr("（已删除）"); }
        mn.ownChange = true;
        return mn;
    }
    if (!hasBaseDoc) {
        // Two-way merge: only-on-one-side auto-merges; modified-on-both conflicts
        if (left && !right) {
            mn.status = MergeNodeStatus::AutoLeft;
            mn.choice = MergeChoice::Left;
            mn.mergedNode = *left;
            mn.mergedSummary = mn.leftSummary;
            mn.ownChange = true;
            return mn;
        }
        if (right && !left) {
            mn.status = MergeNodeStatus::AutoRight;
            mn.choice = MergeChoice::Right;
            mn.mergedNode = *right;
            mn.mergedSummary = mn.rightSummary;
            mn.ownChange = true;
            return mn;
        }
    }

    mn.status = MergeNodeStatus::Conflict;
    mn.choice = MergeChoice::Left;
    mn.isDeletedInOutput = (left == nullptr);
    if (left) { mn.mergedNode = *left; mn.mergedSummary = mn.leftSummary; }
    else { mn.mergedSummary = i18n::tr("（已删除）"); }
    mn.ownChange = true;
    if (!left || !right) {
        mn.conflictReason = i18n::tr("一侧删除了该节点，另一侧进行了修改");
    } else if (!base && hasBaseDoc) {
        mn.conflictReason = i18n::tr("左右双方新增了同名节点但内容不同");
    } else if (left->kind != right->kind) {
        mn.conflictReason = i18n::tr("左右双方将该节点修改为不同类型（%1 与 %2）")
                                .arg(nodeTypeLabel(*left), nodeTypeLabel(*right));
    } else {
        mn.conflictReason = i18n::tr("左右双方均修改了该节点的值");
    }
    return mn;
}

MergeNode mergeNodeThreeWay(const Node* base,
                            const Node* left,
                            const Node* right,
                            const QString& key,
                            const QString& path,
                            const StructuredMergeOptions& opts,
                            bool hasBaseDoc,
                            bool isMultiDocRoot)
{
    // Check if we can descend as a container (Object, Array, or same-tag XmlElement)
    auto nonNullKind = [&](Node::Kind k) -> bool {
        if (base && base->kind != k) return false;
        if (left && left->kind != k) return false;
        if (right && right->kind != k) return false;
        return (base || left || right);
    };

    // If one side deleted an entire container while the other side didn't touch it, auto-delete without noise!
    auto eqPtr = [&](const Node* a, const Node* b) -> bool {
        if (!a && !b) return true;
        if (!a || !b) return false;
        return nodesSemanticallyEqual(*a, *b, opts.ignoreXmlComments, opts.caseInsensitiveKeys);
    };
    if (hasBaseDoc && (!left || !right) && (eqPtr(base, left) || eqPtr(base, right) || eqPtr(left, right))) {
        return makeSingleSideLeaf(base, left, right, key, path, opts, hasBaseDoc);
    }
    // Modify vs Delete on a container is a clear subtree conflict
    if (hasBaseDoc && base && ((left && !right) || (!left && right))) {
        return makeSingleSideLeaf(base, left, right, key, path, opts, hasBaseDoc);
    }
    // Added only on one side: treat as atomic auto-added subtree
    if ((!base || !hasBaseDoc) && ((left && !right) || (!left && right))) {
        return makeSingleSideLeaf(base, left, right, key, path, opts, hasBaseDoc);
    }

    if (nonNullKind(Node::Object)) {
        return mergeObjectThreeWay(base, left, right, key, path, opts, hasBaseDoc);
    }
    if (nonNullKind(Node::Array)) {
        return mergeArrayThreeWay(base, left, right, key, path, opts, hasBaseDoc, isMultiDocRoot);
    }
    if (nonNullKind(Node::XmlElement)) {
        const QString refTag = left ? left->key : (right ? right->key : base->key);
        const bool sameTag = (!base || base->key == refTag)
            && (!left || left->key == refTag)
            && (!right || right->key == refTag);
        if (sameTag) {
            return mergeXmlElementThreeWay(base, left, right, key, path, opts, hasBaseDoc);
        }
    }

    return makeSingleSideLeaf(base, left, right, key, path, opts, hasBaseDoc);
}

} // namespace merge_detail

bool nodesSemanticallyEqual(const Node& a,
                            const Node& b,
                            bool ignoreXmlComments,
                            bool caseInsensitiveKeys)
{
    if (a.kind != b.kind) return false;
    switch (a.kind) {
    case Node::Null:
        return true;
    case Node::Bool:
        return a.boolVal == b.boolVal;
    case Node::Number:
    case Node::String:
    case Node::XmlText:
    case Node::XmlCData:
    case Node::XmlComment:
    case Node::XmlDtd:
        return a.textVal == b.textVal;
    case Node::XmlPI:
        return a.key == b.key && a.textVal == b.textVal;
    case Node::Array:
        if (a.children.size() != b.children.size()) return false;
        for (int i = 0; i < a.children.size(); ++i) {
            if (!nodesSemanticallyEqual(a.children.at(i), b.children.at(i),
                                        ignoreXmlComments, caseInsensitiveKeys)) {
                return false;
            }
        }
        return true;
    case Node::Object: {
        QHash<QString, int> mapA, mapB;
        for (int i = 0; i < a.entries.size(); ++i) {
            mapA.insert(merge_detail::normMergeKey(a.entries.at(i).first, caseInsensitiveKeys), i);
        }
        for (int i = 0; i < b.entries.size(); ++i) {
            mapB.insert(merge_detail::normMergeKey(b.entries.at(i).first, caseInsensitiveKeys), i);
        }
        if (mapA.size() != mapB.size()) return false;
        for (auto it = mapA.cbegin(); it != mapA.cend(); ++it) {
            const auto bIt = mapB.constFind(it.key());
            if (bIt == mapB.cend()) return false;
            if (!nodesSemanticallyEqual(a.entries.at(it.value()).second,
                                        b.entries.at(bIt.value()).second,
                                        ignoreXmlComments, caseInsensitiveKeys)) {
                return false;
            }
        }
        return true;
    }
    case Node::XmlElement: {
        if (a.key != b.key) return false;
        auto aAttrs = a.xmlAttrs;
        auto bAttrs = b.xmlAttrs;
        std::sort(aAttrs.begin(), aAttrs.end());
        std::sort(bAttrs.begin(), bAttrs.end());
        if (aAttrs != bAttrs) return false;
        QVector<const Node*> ca, cb;
        for (const Node& ch : a.children) {
            if (ignoreXmlComments && ch.kind == Node::XmlComment) continue;
            ca.append(&ch);
        }
        for (const Node& ch : b.children) {
            if (ignoreXmlComments && ch.kind == Node::XmlComment) continue;
            cb.append(&ch);
        }
        if (ca.size() != cb.size()) return false;
        for (int i = 0; i < ca.size(); ++i) {
            if (!nodesSemanticallyEqual(*ca.at(i), *cb.at(i), ignoreXmlComments, caseInsensitiveKeys)) {
                return false;
            }
        }
        return true;
    }
    }
    return false;
}

StructuredMergeResult mergeDocumentsThreeWay(const QString& baseText,
                                             const QString& leftText,
                                             const QString& rightText,
                                             const StructuredMergeOptions& options)
{
    StructuredMergeResult res;
    res.format = options.format;
    res.baseRawText = baseText;
    res.leftRawText = leftText;
    res.rightRawText = rightText;
    res.hasBase = !baseText.trimmed().isEmpty();

    if (res.format == textcompare::StructuredFormat::None
        || res.format == textcompare::StructuredFormat::Auto) {
        res.error = i18n::tr("未指定有效的结构化格式（支持 JSON / YAML / TOML / XML / INI）。");
        return res;
    }

    StructuredMergeOptions effOpts = options;
    if (res.format == textcompare::StructuredFormat::Ini) {
        effOpts.caseInsensitiveKeys = true;
    }

    if (res.hasBase && !parseDocument(baseText, res.format, &res.baseDoc)) {
        res.error = i18n::tr("基准文档结构化解析失败：") + res.baseDoc.error;
        return res;
    }
    if (!parseDocument(leftText, res.format, &res.leftDoc)) {
        res.error = i18n::tr("左侧文档结构化解析失败：") + res.leftDoc.error;
        return res;
    }
    if (!parseDocument(rightText, res.format, &res.rightDoc)) {
        res.error = i18n::tr("右侧文档结构化解析失败：") + res.rightDoc.error;
        return res;
    }

    const bool multiYaml = (res.format == textcompare::StructuredFormat::Yaml)
        && ((res.hasBase && res.baseDoc.isMultiDocYaml)
            || res.leftDoc.isMultiDocYaml
            || res.rightDoc.isMultiDocYaml);

    auto wrapMultiYaml = [](const Document& d) -> Node {
        if (d.isMultiDocYaml) return d.root;
        Node arr;
        arr.kind = Node::Array;
        arr.children.append(d.root);
        return arr;
    };

    Node bWrapped, lWrapped, rWrapped;
    const Node* bPtr = nullptr;
    const Node* lPtr = nullptr;
    const Node* rPtr = nullptr;
    if (multiYaml) {
        if (res.hasBase) { bWrapped = wrapMultiYaml(res.baseDoc); bPtr = &bWrapped; }
        lWrapped = wrapMultiYaml(res.leftDoc); lPtr = &lWrapped;
        rWrapped = wrapMultiYaml(res.rightDoc); rPtr = &rWrapped;
    } else {
        bPtr = res.hasBase ? &res.baseDoc.root : nullptr;
        lPtr = &res.leftDoc.root;
        rPtr = &res.rightDoc.root;
    }

    const bool isXml = (res.format == textcompare::StructuredFormat::Xml);
    const QString rootPath = isXml ? QStringLiteral("/") : QStringLiteral("$");
    const QString rootKey = multiYaml ? i18n::tr("YAML 文档流") : rootPath;

    res.root = merge_detail::mergeNodeThreeWay(
        bPtr, lPtr, rPtr, rootKey, rootPath, effOpts, res.hasBase, multiYaml);

    res.mergedDoc.format = res.format;
    res.mergedDoc.isMultiDocYaml = multiYaml;
    res.mergedDoc.hasXmlDecl = res.leftDoc.hasXmlDecl || res.rightDoc.hasXmlDecl
        || (res.hasBase && res.baseDoc.hasXmlDecl);
    res.mergedDoc.xmlVersion = !res.leftDoc.xmlVersion.isEmpty() ? res.leftDoc.xmlVersion
        : (!res.rightDoc.xmlVersion.isEmpty() ? res.rightDoc.xmlVersion : res.baseDoc.xmlVersion);
    res.mergedDoc.xmlStandalone = res.leftDoc.xmlStandalone;
    res.mergedDoc.ok = true;

    res.ok = true;
    QString buildErr;
    if (!rebuildMergedOutput(&res, &buildErr)) {
        res.ok = false;
        res.error = buildErr;
    }
    return res;
}

StructuredMergeResult mergeFilesThreeWay(const QString& basePath,
                                         const QString& leftPath,
                                         const QString& rightPath,
                                         const StructuredMergeOptions& options)
{
    StructuredMergeResult res;
    textcompare::StructuredFormat eff = options.format;
    if (eff == textcompare::StructuredFormat::None || eff == textcompare::StructuredFormat::Auto) {
        eff = textcompare::detectStructuredFormat(leftPath);
        if (eff == textcompare::StructuredFormat::None) eff = textcompare::detectStructuredFormat(rightPath);
        if (eff == textcompare::StructuredFormat::None && !basePath.isEmpty()) {
            eff = textcompare::detectStructuredFormat(basePath);
        }
    }
    if (eff == textcompare::StructuredFormat::None) {
        res.error = i18n::tr("未识别为支持的 JSON / YAML / TOML / XML / INI 结构化文件。");
        return res;
    }

    struct FileMeta {
        textcodec::Encoding encoding = textcodec::Encoding::Utf8;
        bool hasBom = false;
        QByteArray lineEnding = QByteArray("\n");
    };
    auto readFileDecoded = [](const QString& path, QString* textOut,
                              FileMeta* metaOut, QString* err) -> bool {
        QFile f(path);
        const QFileInfo fi(path);
        if (!fi.exists() || !fi.isFile()) {
            if (err) *err = i18n::tr("文件不存在：") + path;
            return false;
        }
        if (fi.size() > static_cast<qint64>(kMaxSemanticInputChars)) {
            if (err) *err = i18n::tr("文件超过 16 MiB 结构化合并上限：") + path;
            return false;
        }
        if (!f.open(QIODevice::ReadOnly)) {
            if (err) *err = i18n::tr("无法读取文件：") + path;
            return false;
        }
        const QByteArray raw = f.read(kMaxSemanticInputChars + 1);
        if (raw.size() > kMaxSemanticInputChars) {
            if (err) *err = i18n::tr("文件超过 16 MiB 结构化合并上限：") + path;
            return false;
        }
        QString decoded;
        FileMeta meta;
        QString decErr;
        if (!textcodec::decodeBytes(raw, &decoded, &meta.encoding, &meta.hasBom, &decErr)) {
            if (err) *err = decErr.isEmpty() ? (i18n::tr("解码文件失败：") + path) : decErr;
            return false;
        }
        meta.lineEnding = textcodec::detectLineEnding(decoded);
        if (textOut) *textOut = std::move(decoded);
        if (metaOut) *metaOut = std::move(meta);
        return true;
    };

    QString baseText, leftText, rightText, readErr;
    FileMeta metaBase, metaLeft, metaRight;
    const bool hasBase = !basePath.trimmed().isEmpty();
    if (hasBase && !readFileDecoded(basePath, &baseText, &metaBase, &readErr)) {
        res.error = readErr;
        return res;
    }
    if (!readFileDecoded(leftPath, &leftText, &metaLeft, &readErr)) {
        res.error = readErr;
        return res;
    }
    if (!readFileDecoded(rightPath, &rightText, &metaRight, &readErr)) {
        res.error = readErr;
        return res;
    }

    StructuredMergeOptions effOpts = options;
    effOpts.format = eff;
    res = mergeDocumentsThreeWay(baseText, leftText, rightText, effOpts);
    const FileMeta& primaryMeta = hasBase ? metaBase : metaLeft;
    res.detectedEncoding = primaryMeta.encoding;
    res.detectedBom = primaryMeta.hasBom;
    res.detectedLineEnding = primaryMeta.lineEnding.isEmpty() ? QByteArray("\n") : primaryMeta.lineEnding;
    return res;
}

} // namespace semantic
