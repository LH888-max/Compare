#include "structuredsemantic.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include "ryml.hpp"
#include "i18n.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <QHash>
#include <QSet>
#include <QStringList>

#include <algorithm>
#include <cstdlib>
#include <mutex>
#include <stdexcept>
#include <string>

namespace semantic {

namespace {


constexpr size_t kMaxRymlAllocBytes = 64ull * 1024ull * 1024ull;
constexpr int kMaxRymlNodesBudget = 200000;

struct RymlParseException : public std::runtime_error {
    explicit RymlParseException(const std::string& msg) : std::runtime_error(msg) {}
};

struct RymlAllocGuard {
    size_t used = 0;
};

void* rymlGuardedAlloc(size_t len, void* /*hint*/, void* userData)
{
    auto* guard = static_cast<RymlAllocGuard*>(userData);
    if (guard) {
        if (len > kMaxRymlAllocBytes || guard->used + len > kMaxRymlAllocBytes) {
            throw RymlParseException("YAML memory budget exceeded");
        }
        guard->used += len;
    }
    void* ptr = std::malloc(len ? len : 1);
    if (!ptr) {
        if (guard && guard->used >= len) guard->used -= len;
        throw RymlParseException("YAML out of memory");
    }
    return ptr;
}

void rymlGuardedFree(void* mem, size_t size, void* userData)
{
    auto* guard = static_cast<RymlAllocGuard*>(userData);
    if (guard && guard->used >= size) {
        guard->used -= size;
    }
    std::free(mem);
}

[[noreturn]] void rymlOnErrorBasic(c4::csubstr msg,
                                   ryml::ErrorDataBasic const& /*errdata*/,
                                   void* /*userData*/)
{
    throw RymlParseException(std::string(msg.str ? msg.str : "YAML error", msg.len));
}

[[noreturn]] void rymlOnErrorParse(c4::csubstr msg,
                                   ryml::ErrorDataParse const& errdata,
                                   void* /*userData*/)
{
    std::string detail(msg.str ? msg.str : "YAML parse error", msg.len);
    if (errdata.ymlloc.line > 0) {
        detail = "line " + std::to_string(errdata.ymlloc.line) + ": " + detail;
    }
    throw RymlParseException(detail);
}

[[noreturn]] void rymlOnErrorVisit(c4::csubstr msg,
                                   ryml::ErrorDataVisit const& /*errdata*/,
                                   void* /*userData*/)
{
    throw RymlParseException(std::string(msg.str ? msg.str : "YAML visit error", msg.len));
}

QString toQString(c4::csubstr s)
{
    if (!s.str || s.len == 0) return QString();
    return QString::fromUtf8(s.str, static_cast<qsizetype>(s.len));
}

Node makeYamlScalarNode(const QString& raw, bool quoted)
{
    Node n;
    if (quoted) {
        n.kind = Node::String;
        n.textVal = raw;
        n.multiline = raw.contains(QLatin1Char('\n'));
        return n;
    }
    if (raw.isEmpty() || raw == QLatin1String("~")
        || raw == QLatin1String("null") || raw == QLatin1String("Null") || raw == QLatin1String("NULL")) {
        n.kind = Node::Null;
        return n;
    }
    if (raw == QLatin1String("true") || raw == QLatin1String("True") || raw == QLatin1String("TRUE")) {
        n.kind = Node::Bool;
        n.boolVal = true;
        return n;
    }
    if (raw == QLatin1String("false") || raw == QLatin1String("False") || raw == QLatin1String("FALSE")) {
        n.kind = Node::Bool;
        n.boolVal = false;
        return n;
    }
    if (isSemanticNumberLexeme(raw)) {
        n.kind = Node::Number;
        n.textVal = raw;
        return n;
    }
    n.kind = Node::String;
    n.textVal = raw;
    n.multiline = raw.contains(QLatin1Char('\n'));
    return n;
}

bool convertRymlNode(ryml::ConstNodeRef src, Node* out, int depth, int* budget, QString* err)
{
    if (depth > kMaxSemanticDepth) {
        if (err) *err = i18n::tr("YAML 嵌套层级过深，已回退为原始文本");
        return false;
    }
    if (*budget <= 0) {
        if (err) *err = i18n::tr("YAML 节点数超过上限，已回退为原始文本");
        return false;
    }
    --(*budget);

    if (!src.valid()) {
        out->kind = Node::Null;
        return true;
    }
    if (src.is_map()) {
        out->kind = Node::Object;
        out->entries.reserve(static_cast<int>(src.num_children()));
        for (const ryml::ConstNodeRef child : src.children()) {
            const QString key = child.has_key() ? toQString(child.key()) : QString();
            Node val;
            if (!convertRymlNode(child, &val, depth + 1, budget, err)) return false;
            out->entries.append({key, std::move(val)});
        }
        return true;
    }
    if (src.is_seq()) {
        out->kind = Node::Array;
        out->children.reserve(static_cast<int>(src.num_children()));
        for (const ryml::ConstNodeRef child : src.children()) {
            Node item;
            if (!convertRymlNode(child, &item, depth + 1, budget, err)) return false;
            out->children.append(std::move(item));
        }
        return true;
    }
    if (!src.has_val()) {
        out->kind = Node::Null;
        return true;
    }
    const bool quoted = src.is_val_quoted();
    if (!quoted && src.val_is_null()) {
        out->kind = Node::Null;
        return true;
    }
    *out = makeYamlScalarNode(toQString(src.val()), quoted);
    return true;
}

int leadingSpaces(const QString& line)
{
    int i = 0;
    while (i < line.size() && line.at(i) == QLatin1Char(' ')) ++i;
    return i;
}

QString stripYamlComment(const QString& s)
{
    bool inSingle = false;
    bool inDouble = false;
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        if (inSingle) {
            if (c == QLatin1Char('\'')) {
                if (i + 1 < s.size() && s.at(i + 1) == QLatin1Char('\'')) ++i;
                else inSingle = false;
            }
            continue;
        }
        if (inDouble) {
            if (c == QLatin1Char('\\')) ++i;
            else if (c == QLatin1Char('"')) inDouble = false;
            continue;
        }
        if (c == QLatin1Char('\'')) inSingle = true;
        else if (c == QLatin1Char('"')) inDouble = true;
        else if (c == QLatin1Char('#')) {
            if (i == 0 || s.at(i - 1) == QLatin1Char(' ') || s.at(i - 1) == QLatin1Char('\t')) {
                return s.left(i).trimmed();
            }
        }
    }
    return s.trimmed();
}

int findYamlColon(const QString& s)
{
    bool inSingle = false;
    bool inDouble = false;
    int bracketDepth = 0;
    int braceDepth = 0;
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        if (inSingle) {
            if (c == QLatin1Char('\'')) {
                if (i + 1 < s.size() && s.at(i + 1) == QLatin1Char('\'')) ++i;
                else inSingle = false;
            }
            continue;
        }
        if (inDouble) {
            if (c == QLatin1Char('\\')) ++i;
            else if (c == QLatin1Char('"')) inDouble = false;
            continue;
        }
        if (c == QLatin1Char('\'')) inSingle = true;
        else if (c == QLatin1Char('"')) inDouble = true;
        else if (c == QLatin1Char('[')) ++bracketDepth;
        else if (c == QLatin1Char(']') && bracketDepth > 0) --bracketDepth;
        else if (c == QLatin1Char('{')) ++braceDepth;
        else if (c == QLatin1Char('}') && braceDepth > 0) --braceDepth;
        else if (c == QLatin1Char(':') && bracketDepth == 0 && braceDepth == 0) {
            if (i + 1 >= s.size() || s.at(i + 1) == QLatin1Char(' ') || s.at(i + 1) == QLatin1Char('\t')) {
                return i;
            }
        }
    }
    return -1;
}

QString unquoteSimpleYamlScalar(const QString& raw)
{
    const QString s = raw.trimmed();
    if (s.size() >= 2 && s.startsWith(QLatin1Char('"')) && s.endsWith(QLatin1Char('"'))) {
        return s.mid(1, s.size() - 2);
    }
    if (s.size() >= 2 && s.startsWith(QLatin1Char('\'')) && s.endsWith(QLatin1Char('\''))) {
        QString inner = s.mid(1, s.size() - 2);
        inner.replace(QStringLiteral("''"), QStringLiteral("'"));
        return inner;
    }
    return s;
}

bool isSeqLine(const QString& content)
{
    return content == QLatin1String("-") || content.startsWith(QLatin1String("- "));
}

QString yamlQuoteIfNeeded(const QString& s, bool isKey = false)
{
    if (s.isEmpty()) return QStringLiteral("\"\"");
    const QString lower = s.toLower();
    bool hasCtrl = false;
    for (const QChar ch : s) {
        if (ch.unicode() < 0x20u) { hasCtrl = true; break; }
    }
    const bool needsQuote =
        lower == QLatin1String("true") || lower == QLatin1String("false")
        || lower == QLatin1String("null") || lower == QLatin1String("yes")
        || lower == QLatin1String("no") || lower == QLatin1String("on")
        || lower == QLatin1String("off") || s == QLatin1String("~")
        || isSemanticNumberLexeme(s)
        || hasCtrl
        || s.startsWith(QLatin1Char(' ')) || s.endsWith(QLatin1Char(' '))
        || s.startsWith(QLatin1Char('\t')) || s.endsWith(QLatin1Char('\t'))
        || s.startsWith(QLatin1Char('#')) || s.startsWith(QLatin1Char('*'))
        || s.startsWith(QLatin1Char('&')) || s.startsWith(QLatin1Char('!'))
        || s.startsWith(QLatin1Char('[')) || s.startsWith(QLatin1Char('{'))
        || s.startsWith(QLatin1Char('\'')) || s.startsWith(QLatin1Char('"'))
        || s.startsWith(QLatin1Char('-')) || s.startsWith(QLatin1Char('|'))
        || s.startsWith(QLatin1Char('>')) || s.startsWith(QLatin1Char('@'))
        || s.startsWith(QLatin1Char('`')) || s.startsWith(QLatin1Char('%'))
        || s.contains(QLatin1String(": ")) || s.endsWith(QLatin1Char(':'))
        || s.contains(QLatin1String(" #"))
        || (isKey && s.contains(QLatin1Char(':')));
    return needsQuote ? jsonEscape(s) : s;
}

bool emitYamlNode(const Node& node, int indent, bool isSeqTop, int depth, QString* out, QString* err)
{
    if (depth > kMaxSemanticDepth) {
        if (err) *err = i18n::tr("YAML 嵌套层级过深，已回退为原始文本");
        return false;
    }
    if (out->size() > kMaxSemanticOutputChars) {
        if (err) *err = i18n::tr("YAML 展开体积超过上限，已回退为原始文本");
        return false;
    }
    const QString pad(indent, QLatin1Char(' '));
    switch (node.kind) {
    case Node::Object: {
        if (node.entries.isEmpty()) { out->append(QLatin1String("{}")); return true; }
        QHash<QString, int> lastIdx;
        for (int i = 0; i < node.entries.size(); ++i) lastIdx.insert(node.entries.at(i).first, i);
        QVector<int> order;
        order.reserve(lastIdx.size());
        for (auto it = lastIdx.constBegin(); it != lastIdx.constEnd(); ++it) order.append(it.value());
        std::sort(order.begin(), order.end(), [&](int a, int b) {
            return node.entries.at(a).first < node.entries.at(b).first;
        });
        for (int i = 0; i < order.size(); ++i) {
            const auto& entry = node.entries.at(order.at(i));
            if (i > 0) out->append(pad);
            out->append(yamlQuoteIfNeeded(entry.first, true));
            out->append(QLatin1Char(':'));
            const Node& v = entry.second;
            const bool complex = (v.kind == Node::Object && !v.entries.isEmpty())
                || (v.kind == Node::Array && !v.children.isEmpty());
            if (complex) {
                out->append(QLatin1Char('\n'));
                out->append(QString(indent + 2, QLatin1Char(' ')));
                if (!emitYamlNode(v, indent + 2, true, depth + 1, out, err)) return false;
            } else if (v.kind == Node::String && v.textVal.contains(QLatin1Char('\n'))) {
                const bool hasTrailingNl = v.textVal.endsWith(QLatin1Char('\n'));
                QString body = v.textVal;
                if (hasTrailingNl) body.chop(1);
                const QStringList bodyLines = body.split(QLatin1Char('\n'));
                bool firstStartsSpace = false;
                for (const QString& ln : bodyLines) {
                    if (!ln.isEmpty()) { firstStartsSpace = ln.startsWith(QLatin1Char(' ')); break; }
                }
                if (firstStartsSpace) {
                    out->append(hasTrailingNl ? QLatin1String(" |2\n") : QLatin1String(" |2-\n"));
                } else {
                    out->append(hasTrailingNl ? QLatin1String(" |\n") : QLatin1String(" |-\n"));
                }
                const QString bodyPad(indent + 2, QLatin1Char(' '));
                for (const QString& ln : bodyLines) {
                    if (!ln.isEmpty()) out->append(bodyPad + ln);
                    out->append(QLatin1Char('\n'));
                }
                continue;
            } else {
                out->append(QLatin1Char(' '));
                if (!emitYamlNode(v, indent + 2, false, depth + 1, out, err)) return false;
            }
            if (i + 1 < order.size()) out->append(QLatin1Char('\n'));
        }
        return true;
    }
    case Node::Array: {
        if (node.children.isEmpty()) { out->append(QLatin1String("[]")); return true; }
        for (int i = 0; i < node.children.size(); ++i) {
            if (i > 0) out->append(pad);
            const Node& item = node.children.at(i);
            const bool complex = (item.kind == Node::Object && !item.entries.isEmpty())
                || (item.kind == Node::Array && !item.children.isEmpty());
            out->append(QLatin1String("- "));
            if (!emitYamlNode(item, indent + 2, complex, depth + 1, out, err)) return false;
            if (i + 1 < node.children.size()) out->append(QLatin1Char('\n'));
        }
        return true;
    }
    case Node::Bool:
        out->append(node.boolVal ? QLatin1String("true") : QLatin1String("false"));
        return true;
    case Node::Null:
        out->append(QLatin1String("null"));
        return true;
    case Node::Number:
        out->append(node.textVal);
        return true;
    case Node::String:
    default:
        out->append(yamlQuoteIfNeeded(node.textVal, false));
        return true;
    }
    Q_UNUSED(isSeqTop);
}

QString buildYamlSliceLabel(const QString& rawText, int index)
{
    QString kindVal;
    QString nameVal;
    bool inMetadata = false;
    int metadataIndent = -1;
    const QStringList lines = rawText.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        const int ind = leadingSpaces(line);
        const QString t = stripYamlComment(line.mid(ind));
        if (t.isEmpty() || t == QLatin1String("---") || t == QLatin1String("...")) continue;
        if (ind == 0 && t.startsWith(QLatin1String("kind:"))) {
            kindVal = unquoteSimpleYamlScalar(t.mid(5));
        } else if (ind == 0 && t == QLatin1String("metadata:")) {
            inMetadata = true;
            metadataIndent = ind;
        } else if (inMetadata) {
            if (ind <= metadataIndent) {
                inMetadata = false;
            } else if (t.startsWith(QLatin1String("name:"))) {
                nameVal = unquoteSimpleYamlScalar(t.mid(5));
                inMetadata = false;
            }
        }
        if (!kindVal.isEmpty() && !nameVal.isEmpty()) break;
    }
    if (!kindVal.isEmpty() && !nameVal.isEmpty()) {
        return i18n::tr("文档 %1 · %2/%3").arg(index + 1).arg(kindVal, nameVal);
    }
    if (!kindVal.isEmpty()) {
        return i18n::tr("文档 %1 · %2").arg(index + 1).arg(kindVal);
    }
    return i18n::tr("文档 %1").arg(index + 1);
}

} // namespace

// Iterative pre-pass before ryml::Tree::resolve() so deeply nested inputs
// and cyclic/self-referential aliases cannot trigger C++ stack overflow inside ryml.
bool validateRymlTreeBeforeResolve(const ryml::Tree& tree, bool* hasRefsOut, QString* err)
{
    *hasRefsOut = false;
    if (tree.empty()) return true;

    struct Frame {
        ryml::id_type id;
        int depth;
    };
    QVector<Frame> stack;
    stack.reserve(64);
    stack.append({tree.root_id(), 0});

    QHash<QString, ryml::id_type> anchorTargets;
    QVector<QPair<ryml::id_type, QString>> refSites;
    int visited = 0;

    while (!stack.isEmpty()) {
        const Frame cur = stack.takeLast();
        if (cur.depth > kMaxSemanticDepth) {
            if (err) *err = i18n::tr("YAML 嵌套层级过深，已回退为原始文本");
            return false;
        }
        if (++visited > kMaxRymlNodesBudget) {
            if (err) *err = i18n::tr("YAML 节点数超过上限，已回退为原始文本");
            return false;
        }
        if (tree.has_val_anchor(cur.id)) {
            anchorTargets.insert(toQString(tree.val_anchor(cur.id)), cur.id);
        }
        if (tree.has_key_anchor(cur.id)) {
            anchorTargets.insert(toQString(tree.key_anchor(cur.id)), cur.id);
        }
        if (tree.is_val_ref(cur.id)) {
            *hasRefsOut = true;
            refSites.append({cur.id, toQString(tree.val_ref(cur.id))});
        }
        if (tree.is_key_ref(cur.id)) {
            *hasRefsOut = true;
            refSites.append({cur.id, toQString(tree.key_ref(cur.id))});
        }
        for (ryml::id_type ch = tree.first_child(cur.id); ch != ryml::NONE; ch = tree.next_sibling(ch)) {
            stack.append({ch, cur.depth + 1});
        }
    }

    if (!*hasRefsOut) return true;

    // Reject direct ancestor cycles (e.g. `a: &x [*x]`) and indirect reference graph cycles
    // before handing off to ryml::Tree::resolve().
    auto isAncestorOrSelf = [&tree](ryml::id_type potentialAncestor, ryml::id_type node) -> bool {
        ryml::id_type cur = node;
        int hops = 0;
        while (cur != ryml::NONE && hops <= kMaxSemanticDepth + 4) {
            if (cur == potentialAncestor) return true;
            cur = tree.parent(cur);
            ++hops;
        }
        return false;
    };

    // Build dependency edges: anchor A -> anchor B if subtree(A) contains ref(*B)
    QHash<QString, QSet<QString>> anchorDeps;
    for (const auto& site : std::as_const(refSites)) {
        const ryml::id_type refNode = site.first;
        const QString& targetName = site.second;
        const auto it = anchorTargets.constFind(targetName);
        if (it == anchorTargets.cend()) continue;
        if (isAncestorOrSelf(it.value(), refNode)) {
            if (err) *err = i18n::tr("YAML 存在循环别名引用，已回退为原始文本");
            return false;
        }
        ryml::id_type anc = tree.parent(refNode);
        int hops = 0;
        while (anc != ryml::NONE && hops <= kMaxSemanticDepth + 4) {
            if (tree.has_val_anchor(anc)) {
                anchorDeps[toQString(tree.val_anchor(anc))].insert(targetName);
            }
            if (tree.has_key_anchor(anc)) {
                anchorDeps[toQString(tree.key_anchor(anc))].insert(targetName);
            }
            anc = tree.parent(anc);
            ++hops;
        }
    }

    // Iterative DFS cycle check on anchor dependency graph
    QHash<QString, int> color; // 0=unvisited, 1=visiting, 2=done
    for (auto it = anchorDeps.cbegin(); it != anchorDeps.cend(); ++it) {
        if (color.value(it.key(), 0) != 0) continue;
        QVector<QPair<QString, bool>> dfs;
        dfs.append({it.key(), false});
        while (!dfs.isEmpty()) {
            const auto top = dfs.takeLast();
            if (top.second) {
                color[top.first] = 2;
                continue;
            }
            const int st = color.value(top.first, 0);
            if (st == 2) continue;
            if (st == 1) {
                if (err) *err = i18n::tr("YAML 存在循环别名引用，已回退为原始文本");
                return false;
            }
            color[top.first] = 1;
            dfs.append({top.first, true});
            const auto depIt = anchorDeps.constFind(top.first);
            if (depIt != anchorDeps.cend()) {
                for (const QString& nxt : depIt.value()) {
                    const int nst = color.value(nxt, 0);
                    if (nst == 1) {
                        if (err) *err = i18n::tr("YAML 存在循环别名引用，已回退为原始文本");
                        return false;
                    }
                    if (nst == 0) dfs.append({nxt, false});
                }
            }
        }
    }

    return true;
}

bool parseYamlDocument(const QString& input, Document* docOut)
{
    static std::once_flag c4InitFlag;
    std::call_once(c4InitFlag, []() {
        c4::set_error_flags(c4::ON_ERROR_THROW);
    });

    docOut->format = textcompare::StructuredFormat::Yaml;
    docOut->ok = false;
    docOut->error.clear();
    if (input.size() > kMaxSemanticInputChars) {
        docOut->error = i18n::tr("文件超过 16 MiB，已回退为原始文本比较");
        return false;
    }

    const QByteArray utf8 = input.toUtf8();
    RymlAllocGuard allocGuard;
    ryml::Callbacks cb;
    cb.m_user_data = &allocGuard;
    cb.m_allocate = &rymlGuardedAlloc;
    cb.m_free = &rymlGuardedFree;
    cb.m_error_basic = &rymlOnErrorBasic;
    cb.m_error_parse = &rymlOnErrorParse;
    cb.m_error_visit = &rymlOnErrorVisit;

    try {
        ryml::Tree tree(cb);
        ryml::EventHandlerTree evtHandler(cb);
        ryml::Parser parser(&evtHandler, ryml::ParserOptions().locations(true));
        const c4::csubstr src(utf8.constData(), static_cast<size_t>(utf8.size()));
        ryml::parse_in_arena(&parser, src, &tree);

        if (tree.empty()) {
            docOut->root = Node{};
            docOut->root.kind = Node::Null;
            docOut->ok = true;
            return true;
        }

        if (tree.size() > static_cast<size_t>(kMaxRymlNodesBudget)) {
            docOut->error = i18n::tr("YAML 节点数超过上限，已回退为原始文本");
            return false;
        }

        bool hasRefs = false;
        QString preErr;
        if (!validateRymlTreeBeforeResolve(tree, &hasRefs, &preErr)) {
            docOut->error = !preErr.isEmpty() ? preErr : i18n::tr("YAML 解析失败，已回退为原始文本");
            return false;
        }

        if (hasRefs) {
            tree.resolve();
        }

        ryml::ConstNodeRef rootRef = tree.crootref();
        if (rootRef.is_stream()) {
            const size_t docs = rootRef.num_children();
            if (docs > 1) {
                Node streamRoot;
                streamRoot.kind = Node::Array;
                streamRoot.children.reserve(static_cast<int>(docs));
                int budget = kMaxRymlNodesBudget;
                QString convErr;
                for (const ryml::ConstNodeRef docChild : rootRef.children()) {
                    Node docNode;
                    if (!convertRymlNode(docChild, &docNode, 1, &budget, &convErr)) {
                        docOut->error = !convErr.isEmpty() ? convErr : i18n::tr("YAML 解析失败，已回退为原始文本");
                        return false;
                    }
                    streamRoot.children.append(std::move(docNode));
                }
                docOut->root = std::move(streamRoot);
                docOut->isMultiDocYaml = true;
                docOut->ok = true;
                return true;
            }
            if (docs == 1) {
                rootRef = rootRef.first_child();
            } else {
                docOut->root = Node{};
                docOut->root.kind = Node::Null;
                docOut->ok = true;
                return true;
            }
        }

        Node root;
        int budget = kMaxRymlNodesBudget;
        QString convErr;
        if (!convertRymlNode(rootRef, &root, 0, &budget, &convErr)) {
            docOut->error = !convErr.isEmpty() ? convErr : i18n::tr("YAML 解析失败，已回退为原始文本");
            return false;
        }
        docOut->root = std::move(root);
        docOut->ok = true;
        return true;
    } catch (const RymlParseException& ex) {
        docOut->error = i18n::tr("YAML 解析失败（%1），已回退为原始文本")
                            .arg(QString::fromUtf8(ex.what()));
        return false;
    } catch (const std::exception& ex) {
        docOut->error = i18n::tr("YAML 解析失败（%1），已回退为原始文本")
                            .arg(QString::fromUtf8(ex.what()));
        return false;
    }
}

bool serializeYamlDocument(const Document& doc, QString* out, QString* error)
{
    if (!out) return false;
    out->clear();
    out->reserve(1024);
    if (doc.isMultiDocYaml && doc.root.kind == Node::Array) {
        for (int i = 0; i < doc.root.children.size(); ++i) {
            if (i > 0) {
                if (!out->endsWith(QLatin1Char('\n'))) out->append(QLatin1Char('\n'));
                out->append(QStringLiteral("---\n"));
            }
            if (!emitYamlNode(doc.root.children.at(i), 0, true, 0, out, error)) return false;
            if (!out->endsWith(QLatin1Char('\n'))) out->append(QLatin1Char('\n'));
        }
        return true;
    }
    if (!emitYamlNode(doc.root, 0, true, 0, out, error)) return false;
    if (!out->endsWith(QLatin1Char('\n'))) out->append(QLatin1Char('\n'));
    return true;
}

bool splitYamlDocuments(const QString& input, QVector<YamlDocSlice>* out)
{
    if (!out) return false;
    out->clear();

    const bool hadTrailingNl = input.endsWith(QLatin1Char('\n'));
    const bool useCrlf = input.contains(QStringLiteral("\r\n"));
    const QString eol = useCrlf ? QStringLiteral("\r\n") : QStringLiteral("\n");

    QStringList lines = input.split(QLatin1Char('\n'));
    if (hadTrailingNl && !lines.isEmpty() && lines.last().isEmpty()) {
        lines.removeLast();
    }
    for (QString& l : lines) {
        if (l.endsWith(QLatin1Char('\r'))) l.chop(1);
    }

    QVector<YamlDocSlice> slices;
    QStringList curLines;
    int curStartLine = 1;
    bool curHasStart = false;
    bool curHasContent = false;
    int blockScalarParentIndent = -1;

    auto flushSlice = [&](int endLine, bool forceKeep) {
        if (!forceKeep && !curHasContent && curLines.isEmpty()) return;
        if (!forceKeep && !curHasContent && !slices.isEmpty()) {
            slices.last().rawText += eol + curLines.join(eol);
            curLines.clear();
            curHasStart = false;
            return;
        }
        YamlDocSlice slice;
        slice.index = slices.size();
        slice.startLine = curStartLine;
        slice.endLine = qMax(curStartLine, endLine);
        slice.rawText = curLines.join(eol);
        slice.hasExplicitStart = curHasStart;
        slice.hasTrailingNewline = true;
        slice.label = buildYamlSliceLabel(slice.rawText, slice.index);
        slices.append(std::move(slice));
        curLines.clear();
        curHasStart = false;
        curHasContent = false;
    };

    for (int i = 0; i < lines.size(); ++i) {
        const QString& line = lines.at(i);
        const int ind = leadingSpaces(line);
        const QString trimmed = line.mid(ind);

        if (blockScalarParentIndent >= 0) {
            if (trimmed.isEmpty() || ind > blockScalarParentIndent) {
                curLines.append(line);
                continue;
            }
            blockScalarParentIndent = -1;
        }

        const bool isDocStart = (ind == 0 && (trimmed == QLatin1String("---")
                                              || trimmed.startsWith(QLatin1String("--- "))
                                              || trimmed.startsWith(QLatin1String("---\t"))));
        const bool isDocEnd = (ind == 0 && trimmed == QLatin1String("..."));

        if (isDocStart) {
            if (curHasContent) {
                flushSlice(i, false);
                curStartLine = i + 1;
            }
            curHasStart = true;
            if (trimmed.size() > 3) {
                curLines.append(trimmed.mid(3).trimmed());
                curHasContent = true;
            }
            continue;
        }

        if (isDocEnd) {
            curLines.append(line);
            flushSlice(i + 1, curHasContent);
            curStartLine = i + 2;
            continue;
        }

        const bool isDirective = (!curHasStart && !curHasContent && ind == 0
                                  && trimmed.startsWith(QLatin1Char('%')));
        if (!trimmed.isEmpty() && !trimmed.startsWith(QLatin1Char('#')) && !isDirective) {
            curHasContent = true;
            const QString clean = stripYamlComment(trimmed);
            const int colon = findYamlColon(clean);
            if (colon >= 0) {
                const QString rhs = clean.mid(colon + 1).trimmed();
                if (rhs.startsWith(QLatin1Char('|')) || rhs.startsWith(QLatin1Char('>'))) {
                    blockScalarParentIndent = ind;
                }
            } else if (isSeqLine(clean)) {
                const QString rhs = clean.size() > 1 ? clean.mid(2).trimmed() : QString();
                if (rhs.startsWith(QLatin1Char('|')) || rhs.startsWith(QLatin1Char('>'))) {
                    blockScalarParentIndent = ind;
                }
            }
        }
        curLines.append(line);
    }

    if (!curLines.isEmpty() || curHasContent || slices.isEmpty()) {
        flushSlice(lines.size(), slices.isEmpty());
    }
    if (!slices.isEmpty()) {
        slices.last().hasTrailingNewline = hadTrailingNl;
    }
    *out = std::move(slices);
    return !out->isEmpty();
}

QString joinYamlDocumentSlices(const QVector<YamlDocSlice>& slices)
{
    if (slices.isEmpty()) return QString();
    bool useCrlf = false;
    for (const YamlDocSlice& s : slices) {
        if (s.rawText.contains(QStringLiteral("\r\n"))) { useCrlf = true; break; }
    }
    const QString eol = useCrlf ? QStringLiteral("\r\n") : QStringLiteral("\n");
    QString out;
    for (int i = 0; i < slices.size(); ++i) {
        const YamlDocSlice& s = slices.at(i);
        if (i > 0 || s.hasExplicitStart) {
            if (!out.isEmpty() && !out.endsWith(QLatin1Char('\n'))) out.append(eol);
            out.append(QStringLiteral("---"));
            out.append(eol);
        }
        out.append(s.rawText);
        if (s.hasTrailingNewline && !out.endsWith(QLatin1Char('\n'))) {
            out.append(eol);
        }
    }
    return out;
}

QString replaceYamlDocumentSlice(const QVector<YamlDocSlice>& slices,
                                 int docIndex,
                                 const QString& newBody)
{
    QVector<YamlDocSlice> copy = slices;
    if (docIndex >= 0 && docIndex < copy.size()) {
        QString body = newBody;
        if (body.endsWith(QStringLiteral("\r\n"))) body.chop(2);
        else if (body.endsWith(QLatin1Char('\n'))) body.chop(1);
        copy[docIndex].rawText = body;
    }
    return joinYamlDocumentSlices(copy);
}

QString yamlDocMatchKey(const Node& docNode)
{
    if (docNode.kind != Node::Object) return QString();
    QString kindVal;
    QString nameVal;
    for (const auto& kv : docNode.entries) {
        if (kv.first == QLatin1String("kind") && kv.second.kind == Node::String) {
            kindVal = kv.second.textVal.trimmed();
        } else if (kv.first == QLatin1String("metadata") && kv.second.kind == Node::Object) {
            for (const auto& mkv : kv.second.entries) {
                if (mkv.first == QLatin1String("name") && mkv.second.kind == Node::String) {
                    nameVal = mkv.second.textVal.trimmed();
                    break;
                }
            }
        } else if (nameVal.isEmpty() && (kv.first == QLatin1String("name") || kv.first == QLatin1String("id"))
                   && (kv.second.kind == Node::String || kv.second.kind == Node::Number)) {
            nameVal = kv.second.textVal.trimmed();
        }
    }
    if (!kindVal.isEmpty() && !nameVal.isEmpty()) return kindVal + QLatin1Char('/') + nameVal;
    if (!nameVal.isEmpty()) return nameVal;
    return kindVal;
}

QString yamlDocNodeDisplayKey(const Node& docNode, int index)
{
    const QString mk = yamlDocMatchKey(docNode);
    if (!mk.isEmpty()) return i18n::tr("文档 %1 · %2").arg(index + 1).arg(mk);
    return i18n::tr("文档 %1").arg(index + 1);
}

} // namespace semantic
