#include "structured_patch_internal.h"

#include <QHash>

#include <memory>
#include <vector>

namespace semantic {
namespace patch_detail {

namespace {

// ---------- JSON / JSONC Span Patcher ----------

struct JsonSpan {
    Node::Kind kind = Node::Null;
    QString key;
    qsizetype entryStart = -1;
    qsizetype entryEnd = -1;
    qsizetype valStart = -1;
    qsizetype valEnd = -1;
    qsizetype commaPos = -1;
    qsizetype prevCommaPos = -1;
    qsizetype closePos = -1;
    std::vector<std::unique_ptr<JsonSpan>> children;
};

struct JsonSpanScanner {
    const QString& src;
    qsizetype pos = 0;

    bool skipWsAndComments()
    {
        const qsizetype n = src.size();
        while (pos < n) {
            const QChar c = src.at(pos);
            if (c == QLatin1Char(' ') || c == QLatin1Char('\t')
                || c == QLatin1Char('\n') || c == QLatin1Char('\r')) {
                ++pos;
                continue;
            }
            if (c == QLatin1Char('/') && pos + 1 < n) {
                const QChar c2 = src.at(pos + 1);
                if (c2 == QLatin1Char('/')) {
                    pos += 2;
                    while (pos < n && src.at(pos) != QLatin1Char('\n') && src.at(pos) != QLatin1Char('\r')) ++pos;
                    continue;
                }
                if (c2 == QLatin1Char('*')) {
                    pos += 2;
                    while (pos + 1 < n && !(src.at(pos) == QLatin1Char('*') && src.at(pos + 1) == QLatin1Char('/'))) ++pos;
                    if (pos + 1 >= n) return false;
                    pos += 2;
                    continue;
                }
            }
            break;
        }
        return true;
    }

    bool parseString(QString* out)
    {
        const qsizetype n = src.size();
        if (pos >= n || src.at(pos) != QLatin1Char('"')) return false;
        ++pos;
        QString val;
        while (pos < n) {
            const QChar c = src.at(pos++);
            if (c == QLatin1Char('"')) {
                if (out) *out = val;
                return true;
            }
            if (c == QLatin1Char('\\')) {
                if (pos >= n) return false;
                const QChar esc = src.at(pos++);
                if (esc == QLatin1Char('u')) {
                    if (pos + 4 > n) return false;
                    bool ok = false;
                    const ushort u = QStringView(src).mid(pos, 4).toUShort(&ok, 16);
                    if (!ok) return false;
                    if (out) val.append(QChar(u));
                    pos += 4;
                } else if (out) {
                    switch (esc.unicode()) {
                    case '"': val.append(QLatin1Char('"')); break;
                    case '\\': val.append(QLatin1Char('\\')); break;
                    case '/': val.append(QLatin1Char('/')); break;
                    case 'b': val.append(QLatin1Char('\b')); break;
                    case 'f': val.append(QLatin1Char('\f')); break;
                    case 'n': val.append(QLatin1Char('\n')); break;
                    case 'r': val.append(QLatin1Char('\r')); break;
                    case 't': val.append(QLatin1Char('\t')); break;
                    default: return false;
                    }
                }
            } else if (out) {
                val.append(c);
            }
        }
        return false;
    }

    bool parseValue(JsonSpan* out, int depth)
    {
        if (depth > kMaxSemanticDepth) return false;
        if (!skipWsAndComments()) return false;
        const qsizetype n = src.size();
        if (pos >= n) return false;
        out->valStart = pos;
        const QChar c = src.at(pos);
        if (c == QLatin1Char('{')) {
            out->kind = Node::Object;
            ++pos;
            if (!skipWsAndComments()) return false;
            if (pos < n && src.at(pos) == QLatin1Char('}')) {
                out->closePos = pos;
                ++pos;
                out->valEnd = pos;
                return true;
            }
            qsizetype lastComma = -1;
            while (pos < n) {
                if (!skipWsAndComments()) return false;
                if (pos < n && src.at(pos) == QLatin1Char('}')) {
                    out->closePos = pos;
                    ++pos;
                    out->valEnd = pos;
                    return true;
                }
                auto entry = std::make_unique<JsonSpan>();
                entry->entryStart = pos;
                entry->prevCommaPos = lastComma;
                if (!parseString(&entry->key)) return false;
                if (!skipWsAndComments()) return false;
                if (pos >= n || src.at(pos) != QLatin1Char(':')) return false;
                ++pos;
                if (!parseValue(entry.get(), depth + 1)) return false;
                entry->entryEnd = pos;
                if (!skipWsAndComments()) return false;
                if (pos < n && src.at(pos) == QLatin1Char(',')) {
                    entry->commaPos = pos;
                    lastComma = pos;
                    ++pos;
                    out->children.push_back(std::move(entry));
                    continue;
                }
                lastComma = -1;
                out->children.push_back(std::move(entry));
                if (pos < n && src.at(pos) == QLatin1Char('}')) {
                    out->closePos = pos;
                    ++pos;
                    out->valEnd = pos;
                    return true;
                }
                return false;
            }
            return false;
        }
        if (c == QLatin1Char('[')) {
            out->kind = Node::Array;
            ++pos;
            if (!skipWsAndComments()) return false;
            if (pos < n && src.at(pos) == QLatin1Char(']')) {
                out->closePos = pos;
                ++pos;
                out->valEnd = pos;
                return true;
            }
            qsizetype lastComma = -1;
            while (pos < n) {
                if (!skipWsAndComments()) return false;
                if (pos < n && src.at(pos) == QLatin1Char(']')) {
                    out->closePos = pos;
                    ++pos;
                    out->valEnd = pos;
                    return true;
                }
                auto item = std::make_unique<JsonSpan>();
                item->entryStart = pos;
                item->prevCommaPos = lastComma;
                if (!parseValue(item.get(), depth + 1)) return false;
                item->entryEnd = pos;
                if (!skipWsAndComments()) return false;
                if (pos < n && src.at(pos) == QLatin1Char(',')) {
                    item->commaPos = pos;
                    lastComma = pos;
                    ++pos;
                    out->children.push_back(std::move(item));
                    continue;
                }
                lastComma = -1;
                out->children.push_back(std::move(item));
                if (pos < n && src.at(pos) == QLatin1Char(']')) {
                    out->closePos = pos;
                    ++pos;
                    out->valEnd = pos;
                    return true;
                }
                return false;
            }
            return false;
        }
        if (c == QLatin1Char('"')) {
            out->kind = Node::String;
            if (!parseString(nullptr)) return false;
            out->valEnd = pos;
            return true;
        }
        if (c == QLatin1Char('t') && QStringView(src).mid(pos, 4) == u"true") {
            out->kind = Node::Bool; pos += 4; out->valEnd = pos; return true;
        }
        if (c == QLatin1Char('f') && QStringView(src).mid(pos, 5) == u"false") {
            out->kind = Node::Bool; pos += 5; out->valEnd = pos; return true;
        }
        if (c == QLatin1Char('n') && QStringView(src).mid(pos, 4) == u"null") {
            out->kind = Node::Null; pos += 4; out->valEnd = pos; return true;
        }
        if (c == QLatin1Char('-') || (c >= QLatin1Char('0') && c <= QLatin1Char('9'))) {
            out->kind = Node::Number;
            while (pos < n) {
                const QChar ch = src.at(pos);
                if ((ch >= QLatin1Char('0') && ch <= QLatin1Char('9'))
                    || ch == QLatin1Char('-') || ch == QLatin1Char('+')
                    || ch == QLatin1Char('.') || ch == QLatin1Char('e') || ch == QLatin1Char('E')) {
                    ++pos;
                } else {
                    break;
                }
            }
            out->valEnd = pos;
            return true;
        }
        return false;
    }
};

QString formatJsonFragment(const Node& node, const QString& baseIndent, const QString& eol)
{
    Document tmp;
    tmp.format = textcompare::StructuredFormat::Json;
    tmp.root = node;
    QString raw;
    if (!serializeJsonDocument(tmp, &raw)) return QString();
    if (raw.endsWith(QLatin1Char('\n'))) raw.chop(1);
    if (raw.contains(QLatin1Char('\n'))) {
        raw.replace(QLatin1Char('\n'), eol + baseIndent);
    }
    return raw;
}

const JsonSpan* findLastKeyChild(const JsonSpan& obj, const QString& key)
{
    for (int i = static_cast<int>(obj.children.size()) - 1; i >= 0; --i) {
        if (obj.children.at(static_cast<size_t>(i))->key == key) {
            return obj.children.at(static_cast<size_t>(i)).get();
        }
    }
    return nullptr;
}

const JsonSpan* findJsonSpan(const JsonSpan& root, const QVector<PathStep>& steps, int count)
{
    const JsonSpan* cur = &root;
    for (int i = 0; i < count; ++i) {
        const PathStep& st = steps.at(i);
        if (st.kind == PathStep::Root) {
            cur = &root;
        } else if (st.kind == PathStep::Key) {
            if (cur->kind != Node::Object) return nullptr;
            cur = findLastKeyChild(*cur, st.name);
            if (!cur) return nullptr;
        } else if (st.kind == PathStep::Index) {
            if (cur->kind != Node::Array || st.index < 0
                || st.index >= static_cast<int>(cur->children.size())) {
                return nullptr;
            }
            cur = cur->children.at(static_cast<size_t>(st.index)).get();
        } else {
            return nullptr;
        }
    }
    return cur;
}

} // namespace

bool patchJsonc(const QString& originalText,
                const QVector<PatchEdit>& edits,
                QString* out)
{
    JsonSpanScanner scanner{originalText, 0};
    JsonSpan rootSpan;
    if (!scanner.parseValue(&rootSpan, 0)) return false;
    const QString eol = detectEol(originalText);

    QVector<TextEdit> textEdits;
    // Group additions per parent object so multiple additions emit clean commas
    struct PendingAdd {
        const JsonSpan* parent = nullptr;
        QString key;
        const Node* value = nullptr;
    };
    QVector<PendingAdd> additions;

    // Track deletions per parent so we don't collide on comma removal
    QHash<const JsonSpan*, QVector<const JsonSpan*>> deletesByParent;

    for (const PatchEdit& e : edits) {
        if (e.steps.size() < 2) return false;
        const JsonSpan* parent = findJsonSpan(rootSpan, e.steps, e.steps.size() - 1);
        if (!parent) return false;
        const PathStep& leaf = e.steps.last();

        if (e.status == DiffStatus::Modified) {
            if (!e.newNode) return false;
            const JsonSpan* target = findJsonSpan(rootSpan, e.steps, e.steps.size());
            if (!target) return false;
            const QString ind = lineIndentAt(originalText, target->entryStart >= 0 ? target->entryStart : target->valStart);
            const QString frag = formatJsonFragment(*e.newNode, ind, eol);
            if (frag.isEmpty()) return false;
            textEdits.append(TextEdit{target->valStart, target->valEnd, frag});
        } else if (e.status == DiffStatus::RightOnly) {
            if (leaf.kind != PathStep::Key || parent->kind != Node::Object || !e.newNode) {
                return false;
            }
            additions.append(PendingAdd{parent, leaf.name, e.newNode});
        } else if (e.status == DiffStatus::LeftOnly) {
            if (leaf.kind != PathStep::Key || parent->kind != Node::Object) {
                return false;
            }
            const JsonSpan* victim = findLastKeyChild(*parent, leaf.name);
            if (!victim) return false;
            deletesByParent[parent].append(victim);
        } else {
            return false;
        }
    }

    // Emit object deletions cleanly (keep valid comma structure)
    for (auto it = deletesByParent.constBegin(); it != deletesByParent.constEnd(); ++it) {
        const JsonSpan* parent = it.key();
        const auto& victims = it.value();
        QVector<const JsonSpan*> remaining;
        for (const auto& ch : parent->children) {
            if (!victims.contains(ch.get())) remaining.append(ch.get());
        }
        // Only handle single-parent deletions safely when we have no mixed additions on the same last element
        bool hasAddOnParent = false;
        for (const auto& a : additions) {
            if (a.parent == parent) { hasAddOnParent = true; break; }
        }
        for (const JsonSpan* v : victims) {
            qsizetype rmStart = v->entryStart;
            qsizetype rmEnd = v->commaPos >= 0 ? (v->commaPos + 1) : v->entryEnd;
            // Expand to full line when entry sits alone on its line
            qsizetype lineStart = rmStart;
            while (lineStart > 0 && (originalText.at(lineStart - 1) == QLatin1Char(' ')
                                     || originalText.at(lineStart - 1) == QLatin1Char('\t'))) {
                --lineStart;
            }
            qsizetype lineEnd = rmEnd;
            while (lineEnd < originalText.size()
                   && (originalText.at(lineEnd) == QLatin1Char(' ')
                       || originalText.at(lineEnd) == QLatin1Char('\t'))) {
                ++lineEnd;
            }
            const bool aloneLeft = (lineStart == 0 || originalText.at(lineStart - 1) == QLatin1Char('\n'));
            const bool aloneRight = (lineEnd < originalText.size()
                                     && (originalText.at(lineEnd) == QLatin1Char('\n')
                                         || originalText.at(lineEnd) == QLatin1Char('\r')));
            if (aloneLeft && aloneRight) {
                rmStart = lineStart;
                rmEnd = lineEnd;
                if (rmEnd < originalText.size() && originalText.at(rmEnd) == QLatin1Char('\r')) ++rmEnd;
                if (rmEnd < originalText.size() && originalText.at(rmEnd) == QLatin1Char('\n')) ++rmEnd;
            }
            textEdits.append(TextEdit{rmStart, rmEnd, QString()});
        }
        if (!remaining.isEmpty() && !hasAddOnParent) {
            const JsonSpan* newLast = remaining.last();
            if (newLast->commaPos >= 0) {
                // Remove now-trailing comma (keeps strict JSON valid)
                textEdits.append(TextEdit{newLast->commaPos, newLast->commaPos + 1, QString()});
            }
        }
    }

    // Group additions per parent object
    QHash<const JsonSpan*, QVector<PendingAdd>> addsByParent;
    for (const PendingAdd& a : additions) addsByParent[a.parent].append(a);
    for (auto it = addsByParent.constBegin(); it != addsByParent.constEnd(); ++it) {
        const JsonSpan* parent = it.key();
        if (parent->closePos < 0) return false;
        const auto& adds = it.value();
        const QString closeInd = lineIndentAt(originalText, parent->closePos);
        const bool multiLine = originalText.mid(parent->valStart, parent->closePos - parent->valStart)
                                   .contains(QLatin1Char('\n'));
        QString entryInd;
        if (!parent->children.empty()) {
            entryInd = lineIndentAt(originalText, parent->children.front()->entryStart);
        } else {
            entryInd = closeInd + QStringLiteral("  ");
        }
        // Check if last surviving child needs a comma
        const auto delList = deletesByParent.value(parent);
        const JsonSpan* lastSurviving = nullptr;
        for (const auto& ch : parent->children) {
            if (!delList.contains(ch.get())) lastSurviving = ch.get();
        }
        if (lastSurviving && lastSurviving->commaPos < 0) {
            textEdits.append(TextEdit{lastSurviving->entryEnd, lastSurviving->entryEnd, QStringLiteral(",")});
        }

        QString insertBuf;
        for (int i = 0; i < adds.size(); ++i) {
            const auto& a = adds.at(i);
            const QString frag = formatJsonFragment(*a.value, multiLine ? entryInd : QString(), eol);
            if (frag.isEmpty()) return false;
            if (multiLine) {
                insertBuf += entryInd + jsonEscape(a.key) + QStringLiteral(": ") + frag;
                if (i + 1 < adds.size()) insertBuf += QLatin1Char(',');
                insertBuf += eol;
            } else {
                if (i > 0) insertBuf += QStringLiteral(", ");
                insertBuf += jsonEscape(a.key) + QStringLiteral(": ") + frag;
            }
        }
        qsizetype insPos = parent->closePos;
        if (multiLine) {
            // Insert before closing brace's leading indentation so brace stays aligned
            qsizetype ls = parent->closePos;
            while (ls > 0 && (originalText.at(ls - 1) == QLatin1Char(' ')
                              || originalText.at(ls - 1) == QLatin1Char('\t'))) {
                --ls;
            }
            if (ls > 0 && originalText.at(ls - 1) == QLatin1Char('\n')) {
                insPos = ls;
            } else {
                insertBuf.prepend(eol);
                insertBuf.append(closeInd);
            }
        } else if (lastSurviving) {
            insertBuf.prepend(QStringLiteral(" "));
        }
        textEdits.append(TextEdit{insPos, insPos, insertBuf});
    }

    return applyTextEdits(originalText, std::move(textEdits), out);
}


} // namespace patch_detail
} // namespace semantic
