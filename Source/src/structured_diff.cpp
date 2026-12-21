#include "structuredsemantic.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace semantic {

namespace {

inline QString zh(const char* s)
{
    return QString::fromUtf8(s);
}

QString normKey(const QString& key, bool ci)
{
    return ci ? key.toLower() : key;
}

QString xmlAttrValue(const Node& elem, const QString& attrName)
{
    for (const auto& pair : elem.xmlAttrs) {
        if (pair.first == attrName) return pair.second;
    }
    return QString();
}

// Compute XML child element key attribute(s) when unique across same-tag children
struct XmlChildKey {
    bool isKeyed = false;
    QString tag;
    QString attrName;
    QString attrValue;
    QString attrName2;
    QString attrValue2;
    int occIndex = 0; // 0-based among same-tag children
};

struct XmlKeySpec {
    QString primary;
    QString secondary;
};

XmlKeySpec detectTagKeySpec(const QVector<const Node*>& leftElems,
                            const QVector<const Node*>& rightElems)
{
    static const QStringList kCandidates = {
        QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("key"),
        QStringLiteral("type"), QStringLiteral("code"), QStringLiteral("Include")
    };
    static const QStringList kSecondaries = {
        QStringLiteral("alt"), QStringLiteral("count"), QStringLiteral("category"),
        QStringLiteral("variant"), QStringLiteral("draft"), QStringLiteral("lang")
    };
    if (leftElems.isEmpty() && rightElems.isEmpty()) return {};
    auto allHaveNonEmpty = [&](const QVector<const Node*>& list, const QString& attr) -> bool {
        for (const Node* n : list) {
            if (xmlAttrValue(*n, attr).isEmpty()) return false;
        }
        return true;
    };
    auto checkUnique = [&](const QVector<const Node*>& list,
                           const QString& a1,
                           const QString& a2) -> bool {
        if (list.isEmpty()) return true;
        QSet<QString> seen;
        for (const Node* n : list) {
            const QString v1 = xmlAttrValue(*n, a1);
            if (v1.isEmpty()) return false;
            const QString key = a2.isEmpty() ? v1 : (v1 + QChar('\x1f') + xmlAttrValue(*n, a2));
            if (seen.contains(key)) return false;
            seen.insert(key);
        }
        return true;
    };
    for (const QString& cand : kCandidates) {
        if (!allHaveNonEmpty(leftElems, cand) || !allHaveNonEmpty(rightElems, cand)) continue;
        if (checkUnique(leftElems, cand, QString()) && checkUnique(rightElems, cand, QString())) {
            return {cand, QString()};
        }
        for (const QString& sec : kSecondaries) {
            if (sec == cand) continue;
            if (checkUnique(leftElems, cand, sec) && checkUnique(rightElems, cand, sec)) {
                return {cand, sec};
            }
        }
    }
    return {};
}

QString formatXPathSegment(const QString& parentPath, const XmlChildKey& ck, int totalSameTag)
{
    const QString base = (parentPath == QLatin1String("/"))
        ? (QLatin1Char('/') + ck.tag)
        : (parentPath + QLatin1Char('/') + ck.tag);
    if (ck.isKeyed) {
        QString e1 = ck.attrValue;
        e1.replace(QLatin1Char('\''), QLatin1String("&apos;"));
        if (!ck.attrName2.isEmpty() && !ck.attrValue2.isEmpty()) {
            QString e2 = ck.attrValue2;
            e2.replace(QLatin1Char('\''), QLatin1String("&apos;"));
            return QStringLiteral("%1[@%2='%3' and @%4='%5']")
                .arg(base, ck.attrName, e1, ck.attrName2, e2);
        }
        return QStringLiteral("%1[@%2='%3']").arg(base, ck.attrName, e1);
    }
    if (totalSameTag > 1) {
        return QStringLiteral("%1[%2]").arg(base).arg(ck.occIndex + 1);
    }
    return base;
}

void tallyStatus(DiffNode* node, DiffResult* res)
{
    node->leafDiffCount = 0;
    if (node->children.isEmpty()) {
        if (node->status != DiffStatus::Equal) {
            node->ownDiff = true;
            node->leafDiffCount = 1;
            ++res->totalLeafDiffs;
            if (node->status == DiffStatus::Modified) ++res->modifiedCount;
            else if (node->status == DiffStatus::LeftOnly) ++res->leftOnlyCount;
            else if (node->status == DiffStatus::RightOnly) ++res->rightOnlyCount;
        }
        return;
    }
    bool anyDiff = false;
    for (DiffNode& child : node->children) {
        tallyStatus(&child, res);
        node->leafDiffCount += child.leafDiffCount;
        if (child.status != DiffStatus::Equal) anyDiff = true;
    }
    if (anyDiff && node->status == DiffStatus::Equal) {
        node->status = DiffStatus::Modified;
    }
}

DiffNode buildSingleSideNode(const Node& node,
                             bool isLeft,
                             const QString& key,
                             const QString& path,
                             const QVector<PathStep>& steps,
                             const DiffOptions& opts)
{
    DiffNode out;
    out.status = isLeft ? DiffStatus::LeftOnly : DiffStatus::RightOnly;
    out.key = key;
    out.path = path;
    out.steps = steps;
    out.displayType = nodeTypeLabel(node);
    const QString summary = formatNodeSummary(node);
    if (isLeft) out.leftValue = summary;
    else out.rightValue = summary;

    if (node.kind == Node::Object) {
        QVector<QPair<QString, Node>> entries = node.entries;
        std::sort(entries.begin(), entries.end(), [&](const auto& a, const auto& b) {
            return normKey(a.first, opts.caseInsensitiveKeys) < normKey(b.first, opts.caseInsensitiveKeys);
        });
        out.children.reserve(entries.size());
        for (const auto& kv : entries) {
            QVector<PathStep> cs = steps;
            cs.append(PathStep{PathStep::Key, kv.first, {}, {}, {}, {}, -1});
            out.children.append(buildSingleSideNode(
                kv.second, isLeft, kv.first, formatJsonPathChild(path, kv.first), cs, opts));
        }
    } else if (node.kind == Node::Array) {
        out.children.reserve(node.children.size());
        for (int i = 0; i < node.children.size(); ++i) {
            QVector<PathStep> cs = steps;
            cs.append(PathStep{PathStep::Index, {}, {}, {}, {}, {}, i});
            out.children.append(buildSingleSideNode(
                node.children.at(i), isLeft, QStringLiteral("[%1]").arg(i),
                formatJsonPathIndex(path, i), cs, opts));
        }
    } else if (node.kind == Node::XmlElement) {
        for (const auto& attr : node.xmlAttrs) {
            DiffNode an;
            an.status = out.status;
            an.key = QLatin1Char('@') + attr.first;
            an.path = (path == QLatin1String("/") ? QString() : path) + QStringLiteral("/@") + attr.first;
            an.steps = steps;
            an.steps.append(PathStep{PathStep::XmlAttr, attr.first, {}, {}, {}, {}, -1});
            an.displayType = zh("属性");
            if (isLeft) an.leftValue = attr.second;
            else an.rightValue = attr.second;
            out.children.append(std::move(an));
        }
        QHash<QString, int> tagCounts;
        for (const Node& c : node.children) {
            if (c.kind == Node::XmlElement) tagCounts[c.key] += 1;
        }
        QHash<QString, int> tagSeen;
        int textIdx = 0;
        int commentIdx = 0;
        int piIdx = 0;
        int dtdIdx = 0;
        for (const Node& c : node.children) {
            if (opts.ignoreXmlComments && c.kind == Node::XmlComment) continue;
            if (c.kind == Node::XmlElement) {
                const int occ = tagSeen[c.key]++;
                XmlChildKey ck{false, c.key, {}, {}, {}, {}, occ};
                QVector<PathStep> cs = steps;
                cs.append(PathStep{PathStep::XmlChildIndex, c.key, {}, {}, {}, {}, occ});
                const QString cp = formatXPathSegment(path, ck, tagCounts.value(c.key, 1));
                out.children.append(buildSingleSideNode(c, isLeft, c.key, cp, cs, opts));
            } else if (c.kind == Node::XmlText || c.kind == Node::XmlCData) {
                QVector<PathStep> cs = steps;
                cs.append(PathStep{PathStep::XmlChildIndex, QStringLiteral("#text"), {}, {}, {}, {}, textIdx});
                const QString cp = (path == QLatin1String("/") ? QString() : path) + QStringLiteral("/text()");
                out.children.append(buildSingleSideNode(c, isLeft, QStringLiteral("#text"), cp, cs, opts));
                ++textIdx;
            } else if (c.kind == Node::XmlComment) {
                QVector<PathStep> cs = steps;
                cs.append(PathStep{PathStep::XmlChildIndex, QStringLiteral("#comment"), {}, {}, {}, {}, commentIdx});
                const QString cp = (path == QLatin1String("/") ? QString() : path) + QStringLiteral("/comment()");
                out.children.append(buildSingleSideNode(c, isLeft, QStringLiteral("#comment"), cp, cs, opts));
                ++commentIdx;
            } else if (c.kind == Node::XmlPI) {
                QVector<PathStep> cs = steps;
                cs.append(PathStep{PathStep::XmlChildIndex, QStringLiteral("#pi"), {}, {}, {}, {}, piIdx});
                const QString cp = (path == QLatin1String("/") ? QString() : path)
                    + QStringLiteral("/processing-instruction()");
                out.children.append(buildSingleSideNode(c, isLeft, QStringLiteral("?") + c.key, cp, cs, opts));
                ++piIdx;
            } else if (c.kind == Node::XmlDtd) {
                QVector<PathStep> cs = steps;
                cs.append(PathStep{PathStep::XmlChildIndex, QStringLiteral("#dtd"), {}, {}, {}, {}, dtdIdx});
                const QString cp = (path == QLatin1String("/") ? QString() : path) + QStringLiteral("/#dtd");
                out.children.append(buildSingleSideNode(c, isLeft, QStringLiteral("#dtd"), cp, cs, opts));
                ++dtdIdx;
            }
        }
    }
    return out;
}

DiffNode diffPair(const Node& left,
                  const Node& right,
                  const QString& key,
                  const QString& path,
                  const QVector<PathStep>& steps,
                  const DiffOptions& opts)
{
    DiffNode out;
    out.key = key;
    out.path = path;
    out.steps = steps;
    if (left.kind != right.kind) {
        out.status = DiffStatus::Modified;
        out.displayType = nodeTypeLabel(left) + QStringLiteral(" → ") + nodeTypeLabel(right);
        out.leftValue = formatNodeSummary(left);
        out.rightValue = formatNodeSummary(right);
        return out;
    }

    out.displayType = nodeTypeLabel(left);
    if (left.kind == Node::Object) {
        QHash<QString, int> lMap;
        QHash<QString, int> rMap;
        QVector<QString> allKeys;
        QSet<QString> seenNorm;
        for (int i = 0; i < left.entries.size(); ++i) {
            const QString nk = normKey(left.entries.at(i).first, opts.caseInsensitiveKeys);
            lMap.insert(nk, i);
            if (!seenNorm.contains(nk)) { seenNorm.insert(nk); allKeys.append(left.entries.at(i).first); }
        }
        for (int i = 0; i < right.entries.size(); ++i) {
            const QString nk = normKey(right.entries.at(i).first, opts.caseInsensitiveKeys);
            rMap.insert(nk, i);
            if (!seenNorm.contains(nk)) { seenNorm.insert(nk); allKeys.append(right.entries.at(i).first); }
        }
        std::sort(allKeys.begin(), allKeys.end(), [&](const QString& a, const QString& b) {
            const QString na = normKey(a, opts.caseInsensitiveKeys);
            const QString nb = normKey(b, opts.caseInsensitiveKeys);
            return na != nb ? (na < nb) : (a < b);
        });
        out.leftValue = zh("%1 个键").arg(lMap.size());
        out.rightValue = zh("%1 个键").arg(rMap.size());
        out.children.reserve(allKeys.size());
        for (const QString& k : allKeys) {
            const QString nk = normKey(k, opts.caseInsensitiveKeys);
            const bool hasL = lMap.contains(nk);
            const bool hasR = rMap.contains(nk);
            QVector<PathStep> cs = steps;
            cs.append(PathStep{PathStep::Key, k, {}, {}, {}, {}, -1});
            const QString cp = formatJsonPathChild(path, k);
            if (hasL && hasR) {
                out.children.append(diffPair(
                    left.entries.at(lMap.value(nk)).second,
                    right.entries.at(rMap.value(nk)).second,
                    left.entries.at(lMap.value(nk)).first, cp, cs, opts));
            } else if (hasL) {
                out.children.append(buildSingleSideNode(
                    left.entries.at(lMap.value(nk)).second, true, k, cp, cs, opts));
            } else {
                out.children.append(buildSingleSideNode(
                    right.entries.at(rMap.value(nk)).second, false, k, cp, cs, opts));
            }
        }
        return out;
    }

    if (left.kind == Node::Array) {
        const int maxN = qMax(left.children.size(), right.children.size());
        out.leftValue = zh("%1 项").arg(left.children.size());
        out.rightValue = zh("%1 项").arg(right.children.size());
        out.children.reserve(maxN);
        for (int i = 0; i < maxN; ++i) {
            QVector<PathStep> cs = steps;
            cs.append(PathStep{PathStep::Index, {}, {}, {}, {}, {}, i});
            const QString cp = formatJsonPathIndex(path, i);
            const QString ck = QStringLiteral("[%1]").arg(i);
            if (i < left.children.size() && i < right.children.size()) {
                out.children.append(diffPair(left.children.at(i), right.children.at(i), ck, cp, cs, opts));
            } else if (i < left.children.size()) {
                out.children.append(buildSingleSideNode(left.children.at(i), true, ck, cp, cs, opts));
            } else {
                out.children.append(buildSingleSideNode(right.children.at(i), false, ck, cp, cs, opts));
            }
        }
        return out;
    }

    if (left.kind == Node::XmlElement) {
        if (left.key != right.key) {
            out.status = DiffStatus::Modified;
            out.leftValue = QLatin1Char('<') + left.key + QLatin1Char('>');
            out.rightValue = QLatin1Char('<') + right.key + QLatin1Char('>');
            return out;
        }
        // 1. Compare attributes
        QHash<QString, QString> lAttrs, rAttrs;
        QSet<QString> allAttrSet;
        for (const auto& a : left.xmlAttrs) { lAttrs.insert(a.first, a.second); allAttrSet.insert(a.first); }
        for (const auto& a : right.xmlAttrs) { rAttrs.insert(a.first, a.second); allAttrSet.insert(a.first); }
        QStringList allAttrs = allAttrSet.values();
        std::sort(allAttrs.begin(), allAttrs.end());
        for (const QString& attr : allAttrs) {
            const bool hl = lAttrs.contains(attr);
            const bool hr = rAttrs.contains(attr);
            DiffNode an;
            an.key = QLatin1Char('@') + attr;
            an.path = (path == QLatin1String("/") ? QString() : path) + QStringLiteral("/@") + attr;
            an.steps = steps;
            an.steps.append(PathStep{PathStep::XmlAttr, attr, {}, {}, {}, {}, -1});
            an.displayType = zh("属性");
            if (hl && hr) {
                an.leftValue = lAttrs.value(attr);
                an.rightValue = rAttrs.value(attr);
                an.status = (an.leftValue == an.rightValue) ? DiffStatus::Equal : DiffStatus::Modified;
            } else if (hl) {
                an.leftValue = lAttrs.value(attr);
                an.status = DiffStatus::LeftOnly;
            } else {
                an.rightValue = rAttrs.value(attr);
                an.status = DiffStatus::RightOnly;
            }
            out.children.append(std::move(an));
        }
        // 2. Group child elements by tag name (preserving tag discovery order)
        QVector<QString> tagOrder;
        QHash<QString, QVector<const Node*>> lByTag, rByTag;
        QVector<const Node*> lText, rText, lComments, rComments, lPis, rPis, lDtds, rDtds;
        for (const Node& c : left.children) {
            if (opts.ignoreXmlComments && c.kind == Node::XmlComment) continue;
            if (c.kind == Node::XmlElement) {
                if (!lByTag.contains(c.key)) tagOrder.append(c.key);
                lByTag[c.key].append(&c);
            } else if (c.kind == Node::XmlText || c.kind == Node::XmlCData) {
                lText.append(&c);
            } else if (c.kind == Node::XmlComment) {
                lComments.append(&c);
            } else if (c.kind == Node::XmlPI) {
                lPis.append(&c);
            } else if (c.kind == Node::XmlDtd) {
                lDtds.append(&c);
            }
        }
        for (const Node& c : right.children) {
            if (opts.ignoreXmlComments && c.kind == Node::XmlComment) continue;
            if (c.kind == Node::XmlElement) {
                if (!lByTag.contains(c.key) && !rByTag.contains(c.key)) tagOrder.append(c.key);
                rByTag[c.key].append(&c);
            } else if (c.kind == Node::XmlText || c.kind == Node::XmlCData) {
                rText.append(&c);
            } else if (c.kind == Node::XmlComment) {
                rComments.append(&c);
            } else if (c.kind == Node::XmlPI) {
                rPis.append(&c);
            } else if (c.kind == Node::XmlDtd) {
                rDtds.append(&c);
            }
        }
        auto emitMiscList = [&](const QVector<const Node*>& lList,
                                const QVector<const Node*>& rList,
                                const QString& stepKey,
                                const QString& labelKey,
                                const QString& pathSuffix) {
            const int maxN = qMax(lList.size(), rList.size());
            for (int i = 0; i < maxN; ++i) {
                QVector<PathStep> cs = steps;
                cs.append(PathStep{PathStep::XmlChildIndex, stepKey, {}, {}, {}, {}, i});
                const QString cp = (path == QLatin1String("/") ? QString() : path) + pathSuffix;
                if (i < lList.size() && i < rList.size()) {
                    const QString lbl = labelKey.isEmpty() ? (QLatin1Char('?') + lList.at(i)->key) : labelKey;
                    out.children.append(diffPair(*lList.at(i), *rList.at(i), lbl, cp, cs, opts));
                } else if (i < lList.size()) {
                    const QString lbl = labelKey.isEmpty() ? (QLatin1Char('?') + lList.at(i)->key) : labelKey;
                    out.children.append(buildSingleSideNode(*lList.at(i), true, lbl, cp, cs, opts));
                } else {
                    const QString lbl = labelKey.isEmpty() ? (QLatin1Char('?') + rList.at(i)->key) : labelKey;
                    out.children.append(buildSingleSideNode(*rList.at(i), false, lbl, cp, cs, opts));
                }
            }
        };
        emitMiscList(lDtds, rDtds, QStringLiteral("#dtd"), QStringLiteral("#dtd"), QStringLiteral("/#dtd"));
        emitMiscList(lPis, rPis, QStringLiteral("#pi"), QString(), QStringLiteral("/processing-instruction()"));
        emitMiscList(lComments, rComments, QStringLiteral("#comment"), QStringLiteral("#comment"), QStringLiteral("/comment()"));
        // Text children
        const int maxTxt = qMax(lText.size(), rText.size());
        for (int i = 0; i < maxTxt; ++i) {
            QVector<PathStep> cs = steps;
            cs.append(PathStep{PathStep::XmlChildIndex, QStringLiteral("#text"), {}, {}, {}, {}, i});
            const QString cp = (path == QLatin1String("/") ? QString() : path) + QStringLiteral("/text()");
            if (i < lText.size() && i < rText.size()) {
                out.children.append(diffPair(*lText.at(i), *rText.at(i), QStringLiteral("#text"), cp, cs, opts));
            } else if (i < lText.size()) {
                out.children.append(buildSingleSideNode(*lText.at(i), true, QStringLiteral("#text"), cp, cs, opts));
            } else {
                out.children.append(buildSingleSideNode(*rText.at(i), false, QStringLiteral("#text"), cp, cs, opts));
            }
        }
        // Element children with smart keyed matching
        for (const QString& tag : tagOrder) {
            const auto lList = lByTag.value(tag);
            const auto rList = rByTag.value(tag);
            const XmlKeySpec keySpec = detectTagKeySpec(lList, rList);
            if (!keySpec.primary.isEmpty()) {
                QHash<QString, const Node*> lKeyed, rKeyed;
                QVector<QPair<QString, QString>> keyOrder;
                QSet<QString> seen;
                auto makeKey = [&](const Node* n) {
                    const QString v1 = xmlAttrValue(*n, keySpec.primary);
                    const QString v2 = keySpec.secondary.isEmpty() ? QString() : xmlAttrValue(*n, keySpec.secondary);
                    return qMakePair(v1, v2);
                };
                for (const Node* n : lList) {
                    const auto kp = makeKey(n);
                    const QString comp = kp.first + QChar('\x1f') + kp.second;
                    lKeyed.insert(comp, n);
                    if (!seen.contains(comp)) { seen.insert(comp); keyOrder.append(kp); }
                }
                for (const Node* n : rList) {
                    const auto kp = makeKey(n);
                    const QString comp = kp.first + QChar('\x1f') + kp.second;
                    rKeyed.insert(comp, n);
                    if (!seen.contains(comp)) { seen.insert(comp); keyOrder.append(kp); }
                }
                for (const auto& kp : keyOrder) {
                    const QString comp = kp.first + QChar('\x1f') + kp.second;
                    XmlChildKey ck{true, tag, keySpec.primary, kp.first, keySpec.secondary, kp.second, 0};
                    QVector<PathStep> cs = steps;
                    cs.append(PathStep{PathStep::XmlChildKey, tag, keySpec.primary, kp.first, keySpec.secondary, kp.second, -1});
                    const QString cp = formatXPathSegment(path, ck, 2);
                    const QString label = (!keySpec.secondary.isEmpty() && !kp.second.isEmpty())
                        ? QStringLiteral("%1[@%2='%3',@%4='%5']").arg(tag, keySpec.primary, kp.first, keySpec.secondary, kp.second)
                        : QStringLiteral("%1[@%2='%3']").arg(tag, keySpec.primary, kp.first);
                    if (lKeyed.contains(comp) && rKeyed.contains(comp)) {
                        out.children.append(diffPair(*lKeyed.value(comp), *rKeyed.value(comp), label, cp, cs, opts));
                    } else if (lKeyed.contains(comp)) {
                        out.children.append(buildSingleSideNode(*lKeyed.value(comp), true, label, cp, cs, opts));
                    } else {
                        out.children.append(buildSingleSideNode(*rKeyed.value(comp), false, label, cp, cs, opts));
                    }
                }
            } else {
                const int maxOcc = qMax(lList.size(), rList.size());
                for (int i = 0; i < maxOcc; ++i) {
                    XmlChildKey ck{false, tag, {}, {}, {}, {}, i};
                    QVector<PathStep> cs = steps;
                    cs.append(PathStep{PathStep::XmlChildIndex, tag, {}, {}, {}, {}, i});
                    const QString cp = formatXPathSegment(path, ck, maxOcc);
                    const QString label = maxOcc > 1 ? QStringLiteral("%1[%2]").arg(tag).arg(i + 1) : tag;
                    if (i < lList.size() && i < rList.size()) {
                        out.children.append(diffPair(*lList.at(i), *rList.at(i), label, cp, cs, opts));
                    } else if (i < lList.size()) {
                        out.children.append(buildSingleSideNode(*lList.at(i), true, label, cp, cs, opts));
                    } else {
                        out.children.append(buildSingleSideNode(*rList.at(i), false, label, cp, cs, opts));
                    }
                }
            }
        }
        return out;
    }

    // Scalar leaf comparison
    out.leftValue = formatNodeSummary(left);
    out.rightValue = formatNodeSummary(right);
    bool equal = false;
    switch (left.kind) {
    case Node::Null: equal = true; break;
    case Node::Bool: equal = (left.boolVal == right.boolVal); break;
    case Node::Number:
    case Node::String:
    case Node::XmlText:
    case Node::XmlCData:
    case Node::XmlComment:
    case Node::XmlDtd:
        equal = (left.textVal == right.textVal);
        break;
    case Node::XmlPI:
        equal = (left.key == right.key && left.textVal == right.textVal);
        break;
    default:
        equal = (out.leftValue == out.rightValue);
        break;
    }
    out.status = equal ? DiffStatus::Equal : DiffStatus::Modified;
    return out;
}

} // namespace

int findXmlChildIndex(const Node& parent, const PathStep& step)
{
    if (step.kind == PathStep::XmlChildKey) {
        for (int i = 0; i < parent.children.size(); ++i) {
            const Node& c = parent.children.at(i);
            if (c.kind == Node::XmlElement && c.key == step.name
                && xmlAttrValue(c, step.matchAttr) == step.matchValue
                && (step.matchAttr2.isEmpty() || xmlAttrValue(c, step.matchAttr2) == step.matchValue2)) {
                return i;
            }
        }
        return -1;
    }
    if (step.kind == PathStep::XmlChildIndex) {
        int occ = 0;
        for (int i = 0; i < parent.children.size(); ++i) {
            const Node& c = parent.children.at(i);
            const bool isText = (step.name == QLatin1String("#text")
                                 && (c.kind == Node::XmlText || c.kind == Node::XmlCData));
            const bool isComment = (step.name == QLatin1String("#comment") && c.kind == Node::XmlComment);
            const bool isPi = (step.name == QLatin1String("#pi") && c.kind == Node::XmlPI);
            const bool isDtd = (step.name == QLatin1String("#dtd") && c.kind == Node::XmlDtd);
            const bool isElem = (c.kind == Node::XmlElement && c.key == step.name);
            if (isText || isComment || isPi || isDtd || isElem) {
                if (occ == step.index) return i;
                ++occ;
            }
        }
    }
    return -1;
}

int findObjectEntryIndex(const Node& parent, const QString& key, bool ci)
{
    const QString target = normKey(key, ci);
    for (int i = 0; i < parent.entries.size(); ++i) {
        if (normKey(parent.entries.at(i).first, ci) == target) return i;
    }
    return -1;
}

QString formatJsonPathChild(const QString& parentPath, const QString& key)
{
    static const QRegularExpression kSimple(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
    if (kSimple.match(key).hasMatch()) {
        return parentPath + QLatin1Char('.') + key;
    }
    QString esc = key;
    esc.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    esc.replace(QLatin1Char('\''), QStringLiteral("\\'"));
    return QStringLiteral("%1['%2']").arg(parentPath, esc);
}

QString formatJsonPathIndex(const QString& parentPath, int index)
{
    return QStringLiteral("%1[%2]").arg(parentPath).arg(index);
}

bool isSemanticNumberLexeme(const QString& s)
{
    static const QRegularExpression kNumRe(
        QStringLiteral("^[+-]?(?:0[xX][0-9a-fA-F](?:[0-9a-fA-F_]*[0-9a-fA-F])?|"
                       "0[oO][0-7](?:[0-7_]*[0-7])?|"
                       "0[bB][01](?:[01_]*[01])?|"
                       "(?:0|[1-9](?:[0-9_]*[0-9])?)"
                       "(?:\\.[0-9](?:[0-9_]*[0-9])?)?"
                       "(?:[eE][+-]?[0-9](?:[0-9_]*[0-9])?)?)$"));
    return kNumRe.match(s).hasMatch();
}

QString formatNodeSummary(const Node& node)
{
    switch (node.kind) {
    case Node::Null: return QStringLiteral("null");
    case Node::Bool: return node.boolVal ? QStringLiteral("true") : QStringLiteral("false");
    case Node::Number: return node.textVal;
    case Node::String:
        if (node.textVal.size() > 160) {
            return node.textVal.left(157) + QStringLiteral("...");
        }
        return node.textVal;
    case Node::Array: return zh("[%1 项]").arg(node.children.size());
    case Node::Object: return zh("{%1 个键}").arg(node.entries.size());
    case Node::XmlElement: return QStringLiteral("<%1>").arg(node.key);
    case Node::XmlText:
    case Node::XmlCData:
    case Node::XmlComment:
    case Node::XmlDtd:
        return node.textVal.size() > 160 ? node.textVal.left(157) + QStringLiteral("...") : node.textVal;
    case Node::XmlPI:
        return QStringLiteral("<?%1 %2?>").arg(node.key, node.textVal);
    }
    return QString();
}

QString nodeTypeLabel(const Node& node)
{
    switch (node.kind) {
    case Node::Null: return zh("空值");
    case Node::Bool: return zh("布尔");
    case Node::Number: return zh("数字");
    case Node::String: return zh("文本");
    case Node::Array: return zh("数组");
    case Node::Object: return zh("对象");
    case Node::XmlElement: return zh("元素");
    case Node::XmlText: return zh("文本");
    case Node::XmlCData: return QStringLiteral("CDATA");
    case Node::XmlComment: return zh("注释");
    case Node::XmlPI: return zh("处理指令");
    case Node::XmlDtd: return QStringLiteral("DTD");
    }
    return QString();
}

QString statusLabel(DiffStatus status)
{
    switch (status) {
    case DiffStatus::Equal: return zh("相同");
    case DiffStatus::Modified: return zh("修改");
    case DiffStatus::LeftOnly: return zh("仅左侧");
    case DiffStatus::RightOnly: return zh("仅右侧");
    }
    return QString();
}

bool parseDocument(const QString& input,
                   textcompare::StructuredFormat format,
                   Document* docOut)
{
    if (!docOut) return false;
    *docOut = Document();
    switch (format) {
    case textcompare::StructuredFormat::Json: return parseJsonDocument(input, docOut);
    case textcompare::StructuredFormat::Xml: return parseXmlDocument(input, docOut);
    case textcompare::StructuredFormat::Ini: return parseIniDocument(input, docOut);
    case textcompare::StructuredFormat::Yaml: return parseYamlDocument(input, docOut);
    case textcompare::StructuredFormat::Toml: return parseTomlDocument(input, docOut);
    default:
        docOut->error = zh("不支持的结构化格式。");
        return false;
    }
}

bool serializeDocument(const Document& doc, QString* out, QString* error)
{
    switch (doc.format) {
    case textcompare::StructuredFormat::Json: return serializeJsonDocument(doc, out, error);
    case textcompare::StructuredFormat::Xml: return serializeXmlDocument(doc, out, error);
    case textcompare::StructuredFormat::Ini: return serializeIniDocument(doc, out, error);
    case textcompare::StructuredFormat::Yaml: return serializeYamlDocument(doc, out, error);
    case textcompare::StructuredFormat::Toml: return serializeTomlDocument(doc, out, error);
    default:
        if (error) *error = zh("不支持的结构化序列化格式。");
        return false;
    }
}

bool canonicalizeText(const QString& input,
                      textcompare::StructuredFormat format,
                      QString* formattedOut,
                      QString* warningOut)
{
    if (!formattedOut) return false;
    if (format == textcompare::StructuredFormat::None || format == textcompare::StructuredFormat::Auto) {
        *formattedOut = input;
        return true;
    }
    Document doc;
    if (!parseDocument(input, format, &doc)) {
        if (warningOut) *warningOut = doc.error;
        return false;
    }
    return serializeDocument(doc, formattedOut, warningOut);
}

DiffResult diffDocuments(const Document& leftDoc,
                         const Document& rightDoc,
                         const DiffOptions& options)
{
    DiffResult res;
    if (!leftDoc.ok || !rightDoc.ok) {
        res.error = !leftDoc.error.isEmpty() ? leftDoc.error : rightDoc.error;
        return res;
    }
    if (leftDoc.format != rightDoc.format) {
        res.error = zh("左右两侧结构化格式不一致，无法执行语义树比较。");
        return res;
    }
    DiffOptions effOpts = options;
    if (leftDoc.format == textcompare::StructuredFormat::Ini) {
        effOpts.caseInsensitiveKeys = true;
    }
    res.format = leftDoc.format;
    const bool isXml = (leftDoc.format == textcompare::StructuredFormat::Xml);
    const QString rootPath = isXml ? QStringLiteral("/") : QStringLiteral("$");
    const QString rootKey = isXml ? QStringLiteral("/") : QStringLiteral("$");
    QVector<PathStep> rootSteps;
    rootSteps.append(PathStep{PathStep::Root, {}, {}, {}, {}, {}, -1});
    res.root = diffPair(leftDoc.root, rightDoc.root, rootKey, rootPath, rootSteps, effOpts);
    tallyStatus(&res.root, &res);
    res.ok = true;
    return res;
}

const Node* findNodeBySteps(const Document& doc,
                            const QVector<PathStep>& steps,
                            bool* isXmlAttr,
                            QString* attrValOut)
{
    if (isXmlAttr) *isXmlAttr = false;
    if (attrValOut) attrValOut->clear();
    const bool ci = (doc.format == textcompare::StructuredFormat::Ini);
    const Node* cur = &doc.root;
    for (int i = 0; i < steps.size(); ++i) {
        const PathStep& st = steps.at(i);
        switch (st.kind) {
        case PathStep::Root:
            cur = &doc.root;
            break;
        case PathStep::Key: {
            if (cur->kind != Node::Object) return nullptr;
            const int idx = findObjectEntryIndex(*cur, st.name, ci);
            if (idx < 0) return nullptr;
            cur = &cur->entries.at(idx).second;
            break;
        }
        case PathStep::Index:
            if (cur->kind != Node::Array || st.index < 0 || st.index >= cur->children.size()) {
                return nullptr;
            }
            cur = &cur->children.at(st.index);
            break;
        case PathStep::XmlChildIndex:
        case PathStep::XmlChildKey: {
            if (cur->kind != Node::XmlElement) return nullptr;
            const int idx = findXmlChildIndex(*cur, st);
            if (idx < 0) return nullptr;
            cur = &cur->children.at(idx);
            break;
        }
        case PathStep::XmlAttr: {
            if (cur->kind != Node::XmlElement) return nullptr;
            for (const auto& a : cur->xmlAttrs) {
                if (a.first == st.name) {
                    if (isXmlAttr) *isXmlAttr = true;
                    if (attrValOut) *attrValOut = a.second;
                    return cur;
                }
            }
            return nullptr;
        }
        }
    }
    return cur;
}

bool applySubtreeMerge(Document* targetDoc,
                       const Document& sourceDoc,
                       const QVector<PathStep>& steps,
                       QString* error)
{
    if (!targetDoc || !targetDoc->ok || !sourceDoc.ok) {
        if (error) *error = zh("文档尚未解析成功，无法执行节点合并。");
        return false;
    }
    if (steps.isEmpty() || (steps.size() == 1 && steps.first().kind == PathStep::Root)) {
        targetDoc->root = sourceDoc.root;
        return true;
    }
    const bool ci = (targetDoc->format == textcompare::StructuredFormat::Ini);
    bool srcIsAttr = false;
    QString srcAttrVal;
    const Node* srcNode = findNodeBySteps(sourceDoc, steps, &srcIsAttr, &srcAttrVal);

    QVector<PathStep> parentSteps = steps.mid(0, steps.size() - 1);
    const PathStep& leaf = steps.last();

    // Navigate mutably to parent in targetDoc
    Node* parent = &targetDoc->root;
    for (const PathStep& st : parentSteps) {
        switch (st.kind) {
        case PathStep::Root:
            parent = &targetDoc->root;
            break;
        case PathStep::Key: {
            if (parent->kind != Node::Object) {
                if (error) *error = zh("目标父节点不是对象，无法合入该节点。");
                return false;
            }
            int idx = findObjectEntryIndex(*parent, st.name, ci);
            if (idx < 0) {
                if (!srcNode) return true; // Deleting already-absent node is a no-op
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
                if (error) *error = zh("目标数组索引不存在，请先合并父节点。");
                return false;
            }
            parent = &parent->children[st.index];
            break;
        case PathStep::XmlChildIndex:
        case PathStep::XmlChildKey: {
            if (parent->kind != Node::XmlElement) {
                if (error) *error = zh("目标父节点不是 XML 元素。");
                return false;
            }
            const int idx = findXmlChildIndex(*parent, st);
            if (idx < 0) {
                if (error) *error = zh("目标 XML 父元素不存在，请先合并父节点。");
                return false;
            }
            parent = &parent->children[idx];
            break;
        }
        case PathStep::XmlAttr:
            if (error) *error = zh("无效的路径层级。");
            return false;
        }
    }

    if (leaf.kind == PathStep::Key) {
        if (parent->kind != Node::Object) {
            if (error) *error = zh("目标父节点不是对象，无法写入键值。");
            return false;
        }
        const int idx = findObjectEntryIndex(*parent, leaf.name, ci);
        if (!srcNode) {
            if (idx >= 0) parent->entries.removeAt(idx);
        } else if (idx >= 0) {
            parent->entries[idx].second = *srcNode;
        } else {
            parent->entries.append({leaf.name, *srcNode});
        }
        return true;
    }

    if (leaf.kind == PathStep::Index) {
        if (parent->kind != Node::Array) {
            if (error) *error = zh("目标父节点不是数组。");
            return false;
        }
        if (!srcNode) {
            if (leaf.index >= 0 && leaf.index < parent->children.size()) {
                parent->children.removeAt(leaf.index);
            }
        } else if (leaf.index >= 0 && leaf.index < parent->children.size()) {
            parent->children[leaf.index] = *srcNode;
        } else {
            parent->children.append(*srcNode);
        }
        return true;
    }

    if (leaf.kind == PathStep::XmlAttr) {
        if (parent->kind != Node::XmlElement) {
            if (error) *error = zh("目标节点不是 XML 元素，无法合并属性。");
            return false;
        }
        int attrIdx = -1;
        for (int i = 0; i < parent->xmlAttrs.size(); ++i) {
            if (parent->xmlAttrs.at(i).first == leaf.name) { attrIdx = i; break; }
        }
        if (!srcNode) {
            if (attrIdx >= 0) parent->xmlAttrs.removeAt(attrIdx);
        } else if (attrIdx >= 0) {
            parent->xmlAttrs[attrIdx].second = srcAttrVal;
        } else {
            parent->xmlAttrs.append({leaf.name, srcAttrVal});
            std::sort(parent->xmlAttrs.begin(), parent->xmlAttrs.end());
        }
        return true;
    }

    if (leaf.kind == PathStep::XmlChildIndex || leaf.kind == PathStep::XmlChildKey) {
        if (parent->kind != Node::XmlElement) {
            if (error) *error = zh("目标父节点不是 XML 元素。");
            return false;
        }
        const int idx = findXmlChildIndex(*parent, leaf);
        if (!srcNode) {
            if (idx >= 0) parent->children.removeAt(idx);
        } else if (idx >= 0) {
            parent->children[idx] = *srcNode;
        } else {
            parent->children.append(*srcNode);
        }
        return true;
    }

    if (error) *error = zh("不支持的合并路径操作。");
    return false;
}

void collectDiffPaths(const DiffNode& node, QVector<QVector<PathStep>>* out)
{
    if (!out) return;
    if (node.ownDiff) {
        out->append(node.steps);
    }
    for (const DiffNode& child : node.children) {
        collectDiffPaths(child, out);
    }
}

} // namespace semantic
