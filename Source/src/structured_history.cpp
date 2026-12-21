#include "structuredsemantic.h"

#include <algorithm>

namespace semantic {

namespace {

inline QString zh(const char* s)
{
    return QString::fromUtf8(s);
}

bool stepsIsStrictAncestor(const QVector<PathStep>& anc, const QVector<PathStep>& desc)
{
    if (anc.size() >= desc.size()) return false;
    for (int i = 0; i < anc.size(); ++i) {
        const auto& x = anc.at(i);
        const auto& y = desc.at(i);
        if (x.kind != y.kind || x.index != y.index || x.name != y.name
            || x.matchAttr != y.matchAttr || x.matchValue != y.matchValue
            || x.matchAttr2 != y.matchAttr2 || x.matchValue2 != y.matchValue2) {
            return false;
        }
    }
    return true;
}

} // namespace

bool stepsEqual(const QVector<PathStep>& a, const QVector<PathStep>& b)
{
    if (a.size() != b.size()) return false;
    for (int i = 0; i < a.size(); ++i) {
        const auto& x = a.at(i);
        const auto& y = b.at(i);
        if (x.kind != y.kind || x.index != y.index || x.name != y.name
            || x.matchAttr != y.matchAttr || x.matchValue != y.matchValue
            || x.matchAttr2 != y.matchAttr2 || x.matchValue2 != y.matchValue2) {
            return false;
        }
    }
    return true;
}

bool captureNodeAtSteps(const Document& doc,
                        const QVector<PathStep>& steps,
                        CapturedNode* out)
{
    if (!out) return false;
    *out = CapturedNode();
    if (!doc.ok) return false;
    if (steps.isEmpty() || (steps.size() == 1 && steps.first().kind == PathStep::Root)) {
        out->existed = true;
        out->node = doc.root;
        return true;
    }
    const bool ci = (doc.format == textcompare::StructuredFormat::Ini);
    const QVector<PathStep> parentSteps = steps.mid(0, steps.size() - 1);
    const PathStep& leaf = steps.last();
    const Node* parent = findNodeBySteps(doc, parentSteps);
    if (!parent) return true;

    if (leaf.kind == PathStep::Key) {
        if (parent->kind != Node::Object) return false;
        const int idx = findObjectEntryIndex(*parent, leaf.name, ci);
        out->key = leaf.name;
        if (idx >= 0) {
            out->existed = true;
            out->insertIndex = idx;
            out->key = parent->entries.at(idx).first;
            out->node = parent->entries.at(idx).second;
        } else {
            out->insertIndex = parent->entries.size();
        }
        return true;
    }
    if (leaf.kind == PathStep::Index) {
        if (parent->kind != Node::Array) return false;
        if (leaf.index >= 0 && leaf.index < parent->children.size()) {
            out->existed = true;
            out->insertIndex = leaf.index;
            out->node = parent->children.at(leaf.index);
        } else {
            out->insertIndex = parent->children.size();
        }
        return true;
    }
    if (leaf.kind == PathStep::XmlAttr) {
        if (parent->kind != Node::XmlElement) return false;
        out->isXmlAttr = true;
        out->key = leaf.name;
        for (int i = 0; i < parent->xmlAttrs.size(); ++i) {
            if (parent->xmlAttrs.at(i).first == leaf.name) {
                out->existed = true;
                out->insertIndex = i;
                out->attrVal = parent->xmlAttrs.at(i).second;
                break;
            }
        }
        return true;
    }
    if (leaf.kind == PathStep::XmlChildIndex || leaf.kind == PathStep::XmlChildKey) {
        if (parent->kind != Node::XmlElement) return false;
        const int idx = findXmlChildIndex(*parent, leaf);
        if (idx >= 0) {
            out->existed = true;
            out->insertIndex = idx;
            out->node = parent->children.at(idx);
        } else {
            out->insertIndex = parent->children.size();
        }
        return true;
    }
    return false;
}

bool applyCapturedNode(Document* doc,
                       const QVector<PathStep>& steps,
                       const CapturedNode& snap,
                       bool replaceInPlace,
                       QString* error)
{
    if (!doc || !doc->ok) {
        if (error) *error = zh("文档尚未解析成功，无法应用回滚快照。");
        return false;
    }
    if (steps.isEmpty() || (steps.size() == 1 && steps.first().kind == PathStep::Root)) {
        doc->root = snap.node;
        return true;
    }
    const bool ci = (doc->format == textcompare::StructuredFormat::Ini);
    const QVector<PathStep> parentSteps = steps.mid(0, steps.size() - 1);
    const PathStep& leaf = steps.last();

    Node* parent = &doc->root;
    for (const PathStep& st : parentSteps) {
        switch (st.kind) {
        case PathStep::Root:
            parent = &doc->root;
            break;
        case PathStep::Key: {
            if (parent->kind != Node::Object) return false;
            int idx = findObjectEntryIndex(*parent, st.name, ci);
            if (idx < 0) {
                if (!snap.existed) return true;
                Node created;
                created.kind = Node::Object;
                parent->entries.append({st.name, std::move(created)});
                idx = parent->entries.size() - 1;
            }
            parent = &parent->entries[idx].second;
            break;
        }
        case PathStep::Index:
            if (parent->kind != Node::Array || st.index < 0 || st.index >= parent->children.size()) {
                return false;
            }
            parent = &parent->children[st.index];
            break;
        case PathStep::XmlChildIndex:
        case PathStep::XmlChildKey: {
            if (parent->kind != Node::XmlElement) return false;
            const int idx = findXmlChildIndex(*parent, st);
            if (idx < 0) return false;
            parent = &parent->children[idx];
            break;
        }
        case PathStep::XmlAttr:
            return false;
        }
    }

    if (leaf.kind == PathStep::Key) {
        if (parent->kind != Node::Object) return false;
        const int idx = findObjectEntryIndex(*parent, leaf.name, ci);
        if (!snap.existed) {
            if (idx >= 0) parent->entries.removeAt(idx);
        } else if (idx >= 0) {
            parent->entries[idx].second = snap.node;
        } else {
            const QString k = !snap.key.isEmpty() ? snap.key : leaf.name;
            const int pos = qBound(0, snap.insertIndex < 0 ? parent->entries.size() : snap.insertIndex,
                                   parent->entries.size());
            parent->entries.insert(pos, {k, snap.node});
        }
        return true;
    }
    if (leaf.kind == PathStep::Index) {
        if (parent->kind != Node::Array) return false;
        if (!snap.existed) {
            const int rmIdx = (leaf.index >= 0 && leaf.index < parent->children.size())
                ? leaf.index
                : snap.insertIndex;
            if (rmIdx >= 0 && rmIdx < parent->children.size()) {
                parent->children.removeAt(rmIdx);
            }
        } else if (replaceInPlace && snap.insertIndex >= 0
                   && snap.insertIndex < parent->children.size()) {
            parent->children[snap.insertIndex] = snap.node;
        } else {
            const int pos = qBound(0, snap.insertIndex < 0 ? parent->children.size() : snap.insertIndex,
                                   parent->children.size());
            parent->children.insert(pos, snap.node);
        }
        return true;
    }
    if (leaf.kind == PathStep::XmlAttr) {
        if (parent->kind != Node::XmlElement) return false;
        int attrIdx = -1;
        for (int i = 0; i < parent->xmlAttrs.size(); ++i) {
            if (parent->xmlAttrs.at(i).first == leaf.name) { attrIdx = i; break; }
        }
        if (!snap.existed) {
            if (attrIdx >= 0) parent->xmlAttrs.removeAt(attrIdx);
        } else if (attrIdx >= 0) {
            parent->xmlAttrs[attrIdx].second = snap.attrVal;
        } else {
            parent->xmlAttrs.append({leaf.name, snap.attrVal});
            std::sort(parent->xmlAttrs.begin(), parent->xmlAttrs.end());
        }
        return true;
    }
    if (leaf.kind == PathStep::XmlChildIndex || leaf.kind == PathStep::XmlChildKey) {
        if (parent->kind != Node::XmlElement) return false;
        const int idx = findXmlChildIndex(*parent, leaf);
        if (!snap.existed) {
            if (idx >= 0) parent->children.removeAt(idx);
        } else if (replaceInPlace && idx >= 0) {
            parent->children[idx] = snap.node;
        } else {
            const int pos = qBound(0, snap.insertIndex < 0 ? parent->children.size() : snap.insertIndex,
                                   parent->children.size());
            parent->children.insert(pos, snap.node);
        }
        return true;
    }
    return false;
}

void sortMergeStepsSafe(const QVector<QVector<PathStep>>& input,
                        const Document& targetDoc,
                        const Document& sourceDoc,
                        QVector<QVector<PathStep>>* out)
{
    if (!out) return;
    out->clear();
    QVector<QVector<PathStep>> uniq;
    for (const auto& s : input) {
        bool dup = false;
        for (const auto& u : uniq) {
            if (stepsEqual(s, u)) { dup = true; break; }
        }
        if (!dup) uniq.append(s);
    }
    QVector<QVector<PathStep>> pruned;
    for (int i = 0; i < uniq.size(); ++i) {
        bool covered = false;
        for (int j = 0; j < uniq.size(); ++j) {
            if (i != j && stepsIsStrictAncestor(uniq.at(j), uniq.at(i))) {
                covered = true;
                break;
            }
        }
        if (!covered) pruned.append(uniq.at(i));
    }
    auto isDeleteOp = [&](const QVector<PathStep>& steps) -> bool {
        return findNodeBySteps(sourceDoc, steps) == nullptr;
    };
    auto isIndexedLeaf = [](const QVector<PathStep>& steps) -> bool {
        if (steps.isEmpty()) return false;
        const auto k = steps.last().kind;
        return k == PathStep::Index || k == PathStep::XmlChildIndex;
    };
    auto sameParent = [](const QVector<PathStep>& a, const QVector<PathStep>& b) -> bool {
        if (a.size() != b.size() || a.isEmpty()) return false;
        for (int i = 0; i + 1 < a.size(); ++i) {
            const auto& x = a.at(i);
            const auto& y = b.at(i);
            if (x.kind != y.kind || x.index != y.index || x.name != y.name
                || x.matchAttr != y.matchAttr || x.matchValue != y.matchValue
                || x.matchAttr2 != y.matchAttr2 || x.matchValue2 != y.matchValue2) {
                return false;
            }
        }
        return true;
    };
    Q_UNUSED(targetDoc);
    std::stable_sort(pruned.begin(), pruned.end(),
                     [&](const QVector<PathStep>& a, const QVector<PathStep>& b) {
        if (sameParent(a, b) && isIndexedLeaf(a) && isIndexedLeaf(b)
            && a.last().kind == b.last().kind && a.last().name == b.last().name) {
            const bool delA = isDeleteOp(a);
            const bool delB = isDeleteOp(b);
            if (delA != delB) return !delA;
            if (delA) return a.last().index > b.last().index;
            return a.last().index < b.last().index;
        }
        return false;
    });
    *out = std::move(pruned);
}

} // namespace semantic
