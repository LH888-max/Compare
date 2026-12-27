#include "structured_merge_internal.h"

#include <algorithm>

namespace semantic {

namespace {

void tallyMergeTree(MergeNode* node, StructuredMergeResult* res)
{
    node->conflictCount = 0;
    node->autoMergedCount = 0;
    if (!node->isContainer) {
        if (node->status == MergeNodeStatus::Conflict) {
            node->conflictCount = 1;
            ++res->conflictCount;
        } else if (node->status == MergeNodeStatus::Resolved) {
            ++res->resolvedCount;
        } else if (node->status == MergeNodeStatus::AutoLeft) {
            node->autoMergedCount = 1;
            ++res->autoLeftCount;
        } else if (node->status == MergeNodeStatus::AutoRight) {
            node->autoMergedCount = 1;
            ++res->autoRightCount;
        } else if (node->status == MergeNodeStatus::AutoBothSame) {
            node->autoMergedCount = 1;
            ++res->autoBothSameCount;
        }
        return;
    }

    bool anyConflict = false;
    bool anyLeft = false;
    bool anyRight = false;
    bool anyBoth = false;
    bool anyResolved = false;
    for (MergeNode& ch : node->children) {
        tallyMergeTree(&ch, res);
        node->conflictCount += ch.conflictCount;
        node->autoMergedCount += ch.autoMergedCount;
        if (ch.status == MergeNodeStatus::Conflict) anyConflict = true;
        else if (ch.status == MergeNodeStatus::Resolved) anyResolved = true;
        else if (ch.status == MergeNodeStatus::AutoLeft) anyLeft = true;
        else if (ch.status == MergeNodeStatus::AutoRight) anyRight = true;
        else if (ch.status == MergeNodeStatus::AutoBothSame) anyBoth = true;
    }

    if (anyConflict) {
        node->status = MergeNodeStatus::Conflict;
    } else if (anyResolved) {
        node->status = MergeNodeStatus::Resolved;
    } else if (anyLeft && !anyRight && !anyBoth) {
        node->status = MergeNodeStatus::AutoLeft;
    } else if (anyRight && !anyLeft && !anyBoth) {
        node->status = MergeNodeStatus::AutoRight;
    } else if (anyLeft || anyRight || anyBoth) {
        node->status = MergeNodeStatus::AutoBothSame;
    } else {
        node->status = MergeNodeStatus::Unchanged;
    }
}

bool materializeMergedNode(const MergeNode& mn, Node* outNode)
{
    if (!mn.isContainer) {
        if (mn.isDeletedInOutput) return false;
        *outNode = mn.mergedNode;
        return true;
    }

    Node n;
    n.kind = mn.containerKind;
    if (n.kind == Node::Object) {
        for (const MergeNode& ch : mn.children) {
            Node childVal;
            if (materializeMergedNode(ch, &childVal)) {
                n.entries.append({ch.key, std::move(childVal)});
            }
        }
        *outNode = std::move(n);
        return true;
    }
    if (n.kind == Node::Array) {
        for (const MergeNode& ch : mn.children) {
            if (ch.isArraySlice) {
                switch (ch.choice) {
                case MergeChoice::Base:
                    for (const Node& it : ch.baseItems) n.children.append(it);
                    break;
                case MergeChoice::Right:
                    for (const Node& it : ch.rightItems) n.children.append(it);
                    break;
                case MergeChoice::BothLeftFirst:
                    for (const Node& it : ch.leftItems) n.children.append(it);
                    for (const Node& it : ch.rightItems) n.children.append(it);
                    break;
                case MergeChoice::BothRightFirst:
                    for (const Node& it : ch.rightItems) n.children.append(it);
                    for (const Node& it : ch.leftItems) n.children.append(it);
                    break;
                case MergeChoice::Left:
                case MergeChoice::Auto:
                default:
                    if (ch.status == MergeNodeStatus::AutoRight) {
                        for (const Node& it : ch.rightItems) n.children.append(it);
                    } else {
                        for (const Node& it : ch.leftItems) n.children.append(it);
                    }
                    break;
                }
            } else {
                Node childVal;
                if (materializeMergedNode(ch, &childVal)) {
                    n.children.append(std::move(childVal));
                }
            }
        }
        *outNode = std::move(n);
        return true;
    }
    if (n.kind == Node::XmlElement) {
        n.key = mn.xmlTag;
        n.xmlNsDecls = mn.mergedXmlNsDecls;
        for (const MergeNode& ch : mn.children) {
            if (ch.isXmlAttr) {
                if (!ch.isDeletedInOutput) {
                    const QString attrName = ch.key.startsWith(QLatin1Char('@')) ? ch.key.mid(1) : ch.key;
                    n.xmlAttrs.append({attrName, ch.mergedAttrVal});
                }
            } else {
                Node childVal;
                if (materializeMergedNode(ch, &childVal)) {
                    n.children.append(std::move(childVal));
                }
            }
        }
        std::sort(n.xmlAttrs.begin(), n.xmlAttrs.end());
        *outNode = std::move(n);
        return true;
    }
    *outNode = mn.mergedNode;
    return !mn.isDeletedInOutput;
}

void applyLeafChoice(MergeNode* node, MergeChoice choice)
{
    node->choice = choice;
    if (node->isXmlAttr) {
        switch (choice) {
        case MergeChoice::Base:
            node->isDeletedInOutput = !node->hasBase;
            node->mergedAttrVal = node->baseAttrVal;
            break;
        case MergeChoice::Right:
            node->isDeletedInOutput = !node->hasRight;
            node->mergedAttrVal = node->rightAttrVal;
            break;
        case MergeChoice::BothLeftFirst:
            node->isDeletedInOutput = (!node->hasLeft && !node->hasRight);
            node->mergedAttrVal = node->leftAttrVal
                + (node->hasLeft && node->hasRight ? QStringLiteral(" ") : QString()) + node->rightAttrVal;
            break;
        case MergeChoice::BothRightFirst:
            node->isDeletedInOutput = (!node->hasLeft && !node->hasRight);
            node->mergedAttrVal = node->rightAttrVal
                + (node->hasLeft && node->hasRight ? QStringLiteral(" ") : QString()) + node->leftAttrVal;
            break;
        case MergeChoice::Left:
        case MergeChoice::Auto:
        default:
            node->isDeletedInOutput = !node->hasLeft;
            node->mergedAttrVal = node->leftAttrVal;
            break;
        }
        node->mergedSummary = node->isDeletedInOutput ? merge_detail::zh("（已删除）") : node->mergedAttrVal;
        node->status = MergeNodeStatus::Resolved;
        return;
    }

    if (node->isArraySlice) {
        QVector<Node> chosen;
        switch (choice) {
        case MergeChoice::Base: chosen = node->baseItems; break;
        case MergeChoice::Right: chosen = node->rightItems; break;
        case MergeChoice::BothLeftFirst:
            chosen = node->leftItems;
            chosen.append(node->rightItems);
            break;
        case MergeChoice::BothRightFirst:
            chosen = node->rightItems;
            chosen.append(node->leftItems);
            break;
        case MergeChoice::Left:
        case MergeChoice::Auto:
        default: chosen = node->leftItems; break;
        }
        node->isDeletedInOutput = chosen.isEmpty();
        node->mergedSummary = merge_detail::formatItemsSummary(chosen);
        node->status = MergeNodeStatus::Resolved;
        return;
    }

    auto combineNodes = [](const Node& first, const Node& second) -> Node {
        if (first.kind == Node::String && second.kind == Node::String) {
            Node n = first;
            n.textVal = first.textVal + QLatin1Char('\n') + second.textVal;
            n.multiline = true;
            return n;
        }
        if (first.kind == Node::Array && second.kind == Node::Array) {
            Node n = first;
            n.children.append(second.children);
            return n;
        }
        return first;
    };

    switch (choice) {
    case MergeChoice::Base:
        node->isDeletedInOutput = !node->hasBase;
        if (node->hasBase) node->mergedNode = node->baseNode;
        break;
    case MergeChoice::Right:
        node->isDeletedInOutput = !node->hasRight;
        if (node->hasRight) node->mergedNode = node->rightNode;
        break;
    case MergeChoice::BothLeftFirst:
        node->isDeletedInOutput = (!node->hasLeft && !node->hasRight);
        if (node->hasLeft && node->hasRight) node->mergedNode = combineNodes(node->leftNode, node->rightNode);
        else if (node->hasLeft) node->mergedNode = node->leftNode;
        else if (node->hasRight) node->mergedNode = node->rightNode;
        break;
    case MergeChoice::BothRightFirst:
        node->isDeletedInOutput = (!node->hasLeft && !node->hasRight);
        if (node->hasLeft && node->hasRight) node->mergedNode = combineNodes(node->rightNode, node->leftNode);
        else if (node->hasRight) node->mergedNode = node->rightNode;
        else if (node->hasLeft) node->mergedNode = node->leftNode;
        break;
    case MergeChoice::Left:
    case MergeChoice::Auto:
    default:
        node->isDeletedInOutput = !node->hasLeft;
        if (node->hasLeft) node->mergedNode = node->leftNode;
        break;
    }
    node->mergedSummary = node->isDeletedInOutput
        ? merge_detail::zh("（已删除）")
        : formatNodeSummary(node->mergedNode);
    node->status = MergeNodeStatus::Resolved;
}

void applyChoiceRecursive(MergeNode* node, MergeChoice choice, bool conflictsOnly)
{
    if (!node->isContainer) {
        if (!conflictsOnly || node->status == MergeNodeStatus::Conflict) {
            applyLeafChoice(node, choice);
        }
        return;
    }
    for (MergeNode& ch : node->children) {
        applyChoiceRecursive(&ch, choice, conflictsOnly);
    }
}

MergeNode* findMergeNodeMut(MergeNode* node, const QString& path)
{
    if (!node) return nullptr;
    if (node->path == path) return node;
    for (MergeNode& ch : node->children) {
        if (MergeNode* hit = findMergeNodeMut(&ch, path)) return hit;
    }
    return nullptr;
}

} // namespace

bool rebuildMergedOutput(StructuredMergeResult* result, QString* error)
{
    if (!result || !result->ok) return false;
    result->autoLeftCount = 0;
    result->autoRightCount = 0;
    result->autoBothSameCount = 0;
    result->resolvedCount = 0;
    result->conflictCount = 0;
    tallyMergeTree(&result->root, result);
    result->clean = (result->conflictCount == 0);

    Node rootNode;
    if (!materializeMergedNode(result->root, &rootNode)) {
        rootNode.kind = Node::Null;
    }
    const bool streamMode = (result->format == textcompare::StructuredFormat::Yaml)
        && ((result->hasBase && result->baseDoc.isMultiDocYaml)
            || result->leftDoc.isMultiDocYaml
            || result->rightDoc.isMultiDocYaml);
    result->mergedDoc.root = std::move(rootNode);
    result->mergedDoc.ok = true;
    result->mergedDoc.isMultiDocYaml = streamMode;
    if (streamMode
        && result->mergedDoc.root.kind == Node::Array
        && result->mergedDoc.root.children.size() == 1) {
        Node single = std::move(result->mergedDoc.root.children.first());
        result->mergedDoc.root = std::move(single);
        result->mergedDoc.isMultiDocYaml = false;
    }

    // Choose best anchor (left vs base vs right) with fewest semantic edits to preserve comments & formatting
    struct AnchorCandidate {
        const QString* raw;
        const Document* doc;
        int dist;
    };
    QVector<AnchorCandidate> candidates;
    auto addCand = [&](const QString& raw, const Document& doc) {
        if (raw.isEmpty() || !doc.ok) return;
        const DiffResult d = diffDocuments(doc, result->mergedDoc);
        if (d.ok) candidates.append({&raw, &doc, d.totalLeafDiffs});
    };
    addCand(result->leftRawText, result->leftDoc);
    if (result->hasBase) addCand(result->baseRawText, result->baseDoc);
    addCand(result->rightRawText, result->rightDoc);
    std::stable_sort(candidates.begin(), candidates.end(), [](const AnchorCandidate& a, const AnchorCandidate& b) {
        return a.dist < b.dist;
    });

    QString outText;
    bool usedFallback = true;
    bool ok = false;
    for (const auto& c : candidates) {
        bool fb = false;
        QString candText;
        if (patchDocumentText(*c.raw, *c.doc, result->mergedDoc, &candText, &fb, error)) {
            if (!fb) {
                outText = std::move(candText);
                usedFallback = false;
                ok = true;
                break;
            }
            if (!ok) {
                outText = std::move(candText);
                usedFallback = true;
                ok = true;
            }
        }
    }
    if (!ok) {
        usedFallback = true;
        ok = serializeDocument(result->mergedDoc, &outText, error);
    }
    if (!ok) return false;

    result->mergedText = std::move(outText);
    result->usedFallbackSerializer = usedFallback;
    return true;
}

bool setMergeNodeChoice(StructuredMergeResult* result,
                        const QString& nodePath,
                        MergeChoice choice,
                        QString* error)
{
    if (!result || !result->ok) {
        if (error) *error = merge_detail::zh("结构化合并结果未就绪。");
        return false;
    }
    MergeNode* target = findMergeNodeMut(&result->root, nodePath);
    if (!target) {
        if (error) *error = merge_detail::zh("未找到指定路径的合并节点：") + nodePath;
        return false;
    }
    applyChoiceRecursive(target, choice, false);
    return rebuildMergedOutput(result, error);
}

bool applyChoiceToAllConflicts(StructuredMergeResult* result,
                               MergeChoice choice,
                               QString* error)
{
    if (!result || !result->ok) return false;
    applyChoiceRecursive(&result->root, choice, true);
    return rebuildMergedOutput(result, error);
}

void collectMergeConflictPaths(const MergeNode& node, QVector<QString>* out)
{
    if (!out) return;
    if (!node.isContainer && node.status == MergeNodeStatus::Conflict) {
        out->append(node.path);
        return;
    }
    for (const MergeNode& ch : node.children) {
        collectMergeConflictPaths(ch, out);
    }
}

void collectMergeChangedPaths(const MergeNode& node, QVector<QString>* out)
{
    if (!out) return;
    if (!node.isContainer && node.status != MergeNodeStatus::Unchanged) {
        out->append(node.path);
        return;
    }
    for (const MergeNode& ch : node.children) {
        collectMergeChangedPaths(ch, out);
    }
}

const MergeNode* findMergeNodeByPath(const MergeNode& root, const QString& path)
{
    if (root.path == path) return &root;
    for (const MergeNode& ch : root.children) {
        if (const MergeNode* hit = findMergeNodeByPath(ch, path)) return hit;
    }
    return nullptr;
}

QString mergeNodeStatusLabel(MergeNodeStatus status)
{
    switch (status) {
    case MergeNodeStatus::Unchanged:    return merge_detail::zh("相同");
    case MergeNodeStatus::AutoLeft:     return merge_detail::zh("自动采左");
    case MergeNodeStatus::AutoRight:    return merge_detail::zh("自动采右");
    case MergeNodeStatus::AutoBothSame: return merge_detail::zh("两侧一致");
    case MergeNodeStatus::Conflict:     return merge_detail::zh("冲突");
    case MergeNodeStatus::Resolved:     return merge_detail::zh("已解决");
    }
    return QString();
}

QString mergeChoiceLabel(MergeChoice choice)
{
    switch (choice) {
    case MergeChoice::Auto:           return merge_detail::zh("自动");
    case MergeChoice::Base:           return merge_detail::zh("基准");
    case MergeChoice::Left:           return merge_detail::zh("左侧");
    case MergeChoice::Right:          return merge_detail::zh("右侧");
    case MergeChoice::BothLeftFirst:  return merge_detail::zh("左+右");
    case MergeChoice::BothRightFirst: return merge_detail::zh("右+左");
    }
    return QString();
}

} // namespace semantic
