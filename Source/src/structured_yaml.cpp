#include "structuredsemantic.h"

#include <QHash>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>

namespace semantic {

namespace {

inline QString zh(const char* s)
{
    return QString::fromUtf8(s);
}

struct YamlLine {
    int lineNo = 0;
    int indent = 0;
    QString raw;
    QString content;
};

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

bool decodeDoubleQuoted(const QString& s, int* posOut, QString* out)
{
    int pos = *posOut;
    if (pos >= s.size() || s.at(pos) != QLatin1Char('"')) return false;
    ++pos;
    QString val;
    while (pos < s.size()) {
        const QChar c = s.at(pos++);
        if (c == QLatin1Char('"')) {
            *posOut = pos;
            *out = val;
            return true;
        }
        if (c == QLatin1Char('\\') && pos < s.size()) {
            const QChar esc = s.at(pos++);
            switch (esc.unicode()) {
            case '"': val.append(QLatin1Char('"')); break;
            case '\\': val.append(QLatin1Char('\\')); break;
            case '/': val.append(QLatin1Char('/')); break;
            case 'b': val.append(QLatin1Char('\b')); break;
            case 'f': val.append(QLatin1Char('\f')); break;
            case 'n': val.append(QLatin1Char('\n')); break;
            case 'r': val.append(QLatin1Char('\r')); break;
            case 't': val.append(QLatin1Char('\t')); break;
            case '0': val.append(QLatin1Char('\0')); break;
            case 'u':
                if (pos + 4 <= s.size()) {
                    bool ok = false;
                    const ushort u = QStringView(s).mid(pos, 4).toUShort(&ok, 16);
                    if (ok) { val.append(QChar(u)); pos += 4; break; }
                }
                val.append(QLatin1Char('u'));
                break;
            case 'U':
                if (pos + 8 <= s.size()) {
                    bool ok = false;
                    const uint u = QStringView(s).mid(pos, 8).toUInt(&ok, 16);
                    if (ok) {
                        val.append(QString::fromUcs4(reinterpret_cast<const char32_t*>(&u), 1));
                        pos += 8;
                        break;
                    }
                }
                val.append(QLatin1Char('U'));
                break;
            default:
                val.append(esc);
                break;
            }
        } else {
            val.append(c);
        }
    }
    return false;
}

bool decodeSingleQuoted(const QString& s, int* posOut, QString* out)
{
    int pos = *posOut;
    if (pos >= s.size() || s.at(pos) != QLatin1Char('\'')) return false;
    ++pos;
    QString val;
    while (pos < s.size()) {
        const QChar c = s.at(pos++);
        if (c == QLatin1Char('\'')) {
            if (pos < s.size() && s.at(pos) == QLatin1Char('\'')) {
                val.append(QLatin1Char('\''));
                ++pos;
            } else {
                *posOut = pos;
                *out = val;
                return true;
            }
        } else {
            val.append(c);
        }
    }
    return false;
}

Node parseYamlScalar(const QString& raw)
{
    Node n;
    const QString s = raw.trimmed();
    if (s.isEmpty() || s == QLatin1String("~") || s == QLatin1String("null")
        || s == QLatin1String("Null") || s == QLatin1String("NULL")) {
        n.kind = Node::Null;
        return n;
    }
    if (s == QLatin1String("true") || s == QLatin1String("True") || s == QLatin1String("TRUE")) {
        n.kind = Node::Bool;
        n.boolVal = true;
        return n;
    }
    if (s == QLatin1String("false") || s == QLatin1String("False") || s == QLatin1String("FALSE")) {
        n.kind = Node::Bool;
        n.boolVal = false;
        return n;
    }
    if (s.startsWith(QLatin1Char('"'))) {
        int pos = 0;
        QString decoded;
        if (decodeDoubleQuoted(s, &pos, &decoded) && pos == s.size()) {
            n.kind = Node::String;
            n.textVal = decoded;
            n.multiline = decoded.contains(QLatin1Char('\n'));
            return n;
        }
    }
    if (s.startsWith(QLatin1Char('\''))) {
        int pos = 0;
        QString decoded;
        if (decodeSingleQuoted(s, &pos, &decoded) && pos == s.size()) {
            n.kind = Node::String;
            n.textVal = decoded;
            n.multiline = decoded.contains(QLatin1Char('\n'));
            return n;
        }
    }
    if (isSemanticNumberLexeme(s)) {
        n.kind = Node::Number;
        n.textVal = s;
        return n;
    }
    n.kind = Node::String;
    n.textVal = s;
    return n;
}

QString unquoteYamlKey(const QString& rawKey)
{
    const QString k = rawKey.trimmed();
    if (k.startsWith(QLatin1Char('"'))) {
        int pos = 0;
        QString out;
        if (decodeDoubleQuoted(k, &pos, &out) && pos == k.size()) return out;
    }
    if (k.startsWith(QLatin1Char('\''))) {
        int pos = 0;
        QString out;
        if (decodeSingleQuoted(k, &pos, &out) && pos == k.size()) return out;
    }
    return k;
}

bool isSeqLine(const QString& content)
{
    return content == QLatin1String("-") || content.startsWith(QLatin1String("- "));
}

struct YamlParser {
    QVector<YamlLine> lines;
    int idx = 0;
    QString error;
    QHash<QString, Node> anchors;
    int aliasExpansions = 0;
    int aliasNodesBudget = 200000;

    static bool countNodeBudget(const Node& node, int* budget, int depth)
    {
        if (depth > kMaxSemanticDepth || *budget <= 0) return false;
        --(*budget);
        for (const Node& c : node.children) {
            if (!countNodeBudget(c, budget, depth + 1)) return false;
        }
        for (const auto& e : node.entries) {
            if (!countNodeBudget(e.second, budget, depth + 1)) return false;
        }
        return true;
    }

    bool parseFlowValue(const QString& s, int* posOut, Node* out, int depth)
    {
        if (depth > kMaxSemanticDepth) {
            error = zh("YAML 嵌套层级过深，已回退为原始文本");
            return false;
        }
        int pos = *posOut;
        const int n = s.size();
        auto skipWs = [&]() {
            while (pos < n && (s.at(pos) == QLatin1Char(' ') || s.at(pos) == QLatin1Char('\t'))) ++pos;
        };
        skipWs();
        if (pos >= n) return false;
        const QChar c = s.at(pos);
        if (c == QLatin1Char('[')) {
            ++pos;
            out->kind = Node::Array;
            skipWs();
            if (pos < n && s.at(pos) == QLatin1Char(']')) { ++pos; *posOut = pos; return true; }
            while (pos < n) {
                skipWs();
                if (pos < n && s.at(pos) == QLatin1Char(']')) { ++pos; *posOut = pos; return true; }
                Node item;
                if (!parseFlowValue(s, &pos, &item, depth + 1)) return false;
                out->children.append(std::move(item));
                skipWs();
                if (pos < n && s.at(pos) == QLatin1Char(',')) { ++pos; continue; }
                if (pos < n && s.at(pos) == QLatin1Char(']')) { ++pos; *posOut = pos; return true; }
                return false;
            }
            return false;
        }
        if (c == QLatin1Char('{')) {
            ++pos;
            out->kind = Node::Object;
            skipWs();
            if (pos < n && s.at(pos) == QLatin1Char('}')) { ++pos; *posOut = pos; return true; }
            while (pos < n) {
                skipWs();
                if (pos < n && s.at(pos) == QLatin1Char('}')) { ++pos; *posOut = pos; return true; }
                QString key;
                if (s.at(pos) == QLatin1Char('"')) {
                    if (!decodeDoubleQuoted(s, &pos, &key)) return false;
                } else if (s.at(pos) == QLatin1Char('\'')) {
                    if (!decodeSingleQuoted(s, &pos, &key)) return false;
                } else {
                    const int start = pos;
                    while (pos < n && s.at(pos) != QLatin1Char(':') && s.at(pos) != QLatin1Char(',') && s.at(pos) != QLatin1Char('}')) {
                        ++pos;
                    }
                    key = s.mid(start, pos - start).trimmed();
                }
                skipWs();
                if (pos >= n || s.at(pos) != QLatin1Char(':')) {
                    Node nv; nv.kind = Node::Null;
                    out->entries.append({key, std::move(nv)});
                } else {
                    ++pos;
                    skipWs();
                    Node val;
                    if (pos < n && (s.at(pos) == QLatin1Char(',') || s.at(pos) == QLatin1Char('}'))) {
                        val.kind = Node::Null;
                    } else if (!parseFlowValue(s, &pos, &val, depth + 1)) {
                        return false;
                    }
                    out->entries.append({key, std::move(val)});
                }
                skipWs();
                if (pos < n && s.at(pos) == QLatin1Char(',')) { ++pos; continue; }
                if (pos < n && s.at(pos) == QLatin1Char('}')) { ++pos; *posOut = pos; return true; }
                return false;
            }
            return false;
        }
        if (c == QLatin1Char('"')) {
            QString decoded;
            if (!decodeDoubleQuoted(s, &pos, &decoded)) return false;
            out->kind = Node::String;
            out->textVal = decoded;
            *posOut = pos;
            return true;
        }
        if (c == QLatin1Char('\'')) {
            QString decoded;
            if (!decodeSingleQuoted(s, &pos, &decoded)) return false;
            out->kind = Node::String;
            out->textVal = decoded;
            *posOut = pos;
            return true;
        }
        if (c == QLatin1Char('*')) {
            const int start = pos + 1;
            int end = start;
            while (end < n && s.at(end) != QLatin1Char(',') && s.at(end) != QLatin1Char(']')
                   && s.at(end) != QLatin1Char('}') && !s.at(end).isSpace()) {
                ++end;
            }
            const QString refName = s.mid(start, end - start).trimmed();
            if (anchors.contains(refName)) {
                if (aliasExpansions >= 4096) {
                    error = zh("YAML 别名展开次数超过安全上限，已回退为原始文本");
                    return false;
                }
                const Node& targetNode = anchors.value(refName);
                int budget = aliasNodesBudget;
                if (!countNodeBudget(targetNode, &budget, depth)) {
                    error = zh("YAML 别名展开节点数超过安全上限，已回退为原始文本");
                    return false;
                }
                aliasNodesBudget = budget;
                ++aliasExpansions;
                *out = targetNode;
                *posOut = end;
                return true;
            }
        }
        const int start = pos;
        while (pos < n && s.at(pos) != QLatin1Char(',') && s.at(pos) != QLatin1Char(']') && s.at(pos) != QLatin1Char('}')) {
            ++pos;
        }
        *out = parseYamlScalar(s.mid(start, pos - start));
        *posOut = pos;
        return true;
    }

    QString extractAnchor(QString* valueText)
    {
        if (!valueText->startsWith(QLatin1Char('&'))) return QString();
        int i = 1;
        while (i < valueText->size() && !valueText->at(i).isSpace()) ++i;
        const QString anchor = valueText->mid(1, i - 1);
        *valueText = valueText->mid(i).trimmed();
        return anchor;
    }

    bool parseInlineOrScalar(const QString& rawVal, int parentIndent, Node* out, int depth)
    {
        QString val = rawVal.trimmed();
        const QString anchor = extractAnchor(&val);
        if (val.startsWith(QLatin1Char('*')) && !val.contains(QLatin1Char(' '))) {
            const QString refName = val.mid(1).trimmed();
            if (anchors.contains(refName) && aliasExpansions < 4096) {
                const Node& targetNode = anchors.value(refName);
                int budget = aliasNodesBudget;
                if (!countNodeBudget(targetNode, &budget, depth)) {
                    error = zh("YAML 别名展开节点数超过安全上限，已回退为原始文本");
                    return false;
                }
                aliasNodesBudget = budget;
                ++aliasExpansions;
                *out = targetNode;
                return true;
            }
        }
        if (val.startsWith(QLatin1Char('|')) || val.startsWith(QLatin1Char('>'))) {
            const bool folded = val.startsWith(QLatin1Char('>'));
            const bool stripChomp = val.contains(QLatin1Char('-'));
            const bool keepChomp = val.contains(QLatin1Char('+'));
            int explicitIndent = 0;
            for (const QChar ch : val.mid(1)) {
                if (ch.isDigit()) { explicitIndent = ch.digitValue(); break; }
            }
            QStringList blockLines;
            int blockBaseIndent = explicitIndent > 0 ? parentIndent + explicitIndent : -1;
            while (idx < lines.size()) {
                const YamlLine& next = lines.at(idx);
                if (next.content.isEmpty()) {
                    blockLines.append(QString());
                    ++idx;
                    continue;
                }
                if (next.indent <= parentIndent) break;
                if (blockBaseIndent < 0) blockBaseIndent = next.indent;
                if (next.indent < blockBaseIndent) break;
                blockLines.append(next.raw.mid(qMin(blockBaseIndent, next.raw.size())));
                ++idx;
            }
            while (!keepChomp && !blockLines.isEmpty() && blockLines.last().isEmpty()) {
                blockLines.removeLast();
            }
            QString joined;
            if (folded) {
                for (int i = 0; i < blockLines.size(); ++i) {
                    if (i > 0) {
                        joined.append(blockLines.at(i).isEmpty() || blockLines.at(i - 1).isEmpty()
                                          ? QLatin1Char('\n') : QLatin1Char(' '));
                    }
                    joined.append(blockLines.at(i));
                }
            } else {
                joined = blockLines.join(QLatin1Char('\n'));
            }
            if (!stripChomp && !joined.isEmpty()) joined.append(QLatin1Char('\n'));
            out->kind = Node::String;
            out->textVal = joined;
            out->multiline = true;
            if (!anchor.isEmpty()) anchors.insert(anchor, *out);
            return true;
        }
        if ((val.startsWith(QLatin1Char('[')) && !val.startsWith(QLatin1String("${{")))
            || val.startsWith(QLatin1Char('{'))) {
            int pos = 0;
            if (parseFlowValue(val, &pos, out, depth) && val.mid(pos).trimmed().isEmpty()) {
                if (!anchor.isEmpty()) anchors.insert(anchor, *out);
                return true;
            }
            if (!error.isEmpty()) return false;
        }
        *out = parseYamlScalar(val);
        if (!anchor.isEmpty()) anchors.insert(anchor, *out);
        return true;
    }

    bool parseNestedValue(const QString& valStr, int curIndent, Node* out, int depth)
    {
        if (valStr.isEmpty() || (valStr.startsWith(QLatin1Char('&')) && !valStr.contains(QLatin1Char(' ')))) {
            const QString anchor = valStr.startsWith(QLatin1Char('&')) ? valStr.mid(1).trimmed() : QString();
            int peek = idx;
            while (peek < lines.size() && lines.at(peek).content.isEmpty()) ++peek;
            if (peek < lines.size() && lines.at(peek).indent > curIndent) {
                if (!parseBlock(curIndent + 1, out, depth + 1)) return false;
            } else if (peek < lines.size() && lines.at(peek).indent == curIndent
                       && isSeqLine(lines.at(peek).content)) {
                if (!parseBlock(curIndent, out, depth + 1)) return false;
            } else {
                out->kind = Node::Null;
            }
            if (!anchor.isEmpty()) anchors.insert(anchor, *out);
            return true;
        }
        return parseInlineOrScalar(valStr, curIndent, out, depth + 1);
    }

    bool parseBlock(int minIndent, Node* out, int depth)
    {
        if (depth > kMaxSemanticDepth) {
            error = zh("YAML 嵌套层级过深，已回退为原始文本");
            return false;
        }
        while (idx < lines.size() && lines.at(idx).content.isEmpty()) ++idx;
        if (idx >= lines.size() || lines.at(idx).indent < minIndent) {
            out->kind = Node::Null;
            return true;
        }
        const int curIndent = lines.at(idx).indent;
        if (isSeqLine(lines.at(idx).content)) {
            out->kind = Node::Array;
            while (idx < lines.size()) {
                while (idx < lines.size() && lines.at(idx).content.isEmpty()) ++idx;
                if (idx >= lines.size()) break;
                const YamlLine& cur = lines.at(idx);
                if (cur.indent != curIndent || !isSeqLine(cur.content)) break;
                ++idx;
                const QString restTrim = stripYamlComment(cur.content.size() > 1 ? cur.content.mid(2) : QString());
                Node item;
                if (restTrim.isEmpty()) {
                    if (!parseBlock(curIndent + 1, &item, depth + 1)) return false;
                } else {
                    const int colon = findYamlColon(restTrim);
                    if (colon > 0 && !restTrim.startsWith(QLatin1Char('{')) && !restTrim.startsWith(QLatin1Char('['))) {
                        const int itemIndent = curIndent + 2;
                        item.kind = Node::Object;
                        Node firstVal;
                        if (!parseNestedValue(restTrim.mid(colon + 1).trimmed(), itemIndent, &firstVal, depth)) return false;
                        item.entries.append({unquoteYamlKey(restTrim.left(colon)), std::move(firstVal)});
                        while (idx < lines.size()) {
                            while (idx < lines.size() && lines.at(idx).content.isEmpty()) ++idx;
                            if (idx >= lines.size() || lines.at(idx).indent != itemIndent) break;
                            const QString sib = stripYamlComment(lines.at(idx).content);
                            if (isSeqLine(sib)) break;
                            const int sc = findYamlColon(sib);
                            if (sc <= 0) break;
                            ++idx;
                            Node sv;
                            if (!parseNestedValue(sib.mid(sc + 1).trimmed(), itemIndent, &sv, depth)) return false;
                            item.entries.append({unquoteYamlKey(sib.left(sc)), std::move(sv)});
                        }
                    } else {
                        if (!parseInlineOrScalar(restTrim, curIndent, &item, depth + 1)) return false;
                    }
                }
                out->children.append(std::move(item));
            }
            return true;
        }

        const QString firstClean = stripYamlComment(lines.at(idx).content);
        if (findYamlColon(firstClean) > 0 && !firstClean.startsWith(QLatin1Char('{')) && !firstClean.startsWith(QLatin1Char('['))) {
            out->kind = Node::Object;
            while (idx < lines.size()) {
                while (idx < lines.size() && lines.at(idx).content.isEmpty()) ++idx;
                if (idx >= lines.size() || lines.at(idx).indent != curIndent) break;
                const QString clean = stripYamlComment(lines.at(idx).content);
                if (clean == QLatin1String("---") || clean == QLatin1String("...") || isSeqLine(clean)) break;
                const int colon = findYamlColon(clean);
                if (colon <= 0) break;
                ++idx;
                Node valNode;
                if (!parseNestedValue(clean.mid(colon + 1).trimmed(), curIndent, &valNode, depth)) return false;
                out->entries.append({unquoteYamlKey(clean.left(colon)), std::move(valNode)});
            }
            return true;
        }

        ++idx;
        return parseInlineOrScalar(firstClean, curIndent, out, depth + 1);
    }
};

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
        if (err) *err = zh("YAML 嵌套层级过深，已回退为原始文本");
        return false;
    }
    if (out->size() > kMaxSemanticOutputChars) {
        if (err) *err = zh("YAML 展开体积超过上限，已回退为原始文本");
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

} // namespace

bool parseYamlDocument(const QString& input, Document* docOut)
{
    docOut->format = textcompare::StructuredFormat::Yaml;
    docOut->ok = false;
    docOut->error.clear();
    if (input.size() > kMaxSemanticInputChars) {
        docOut->error = zh("文件超过 16 MiB，已回退为原始文本比较");
        return false;
    }

    QVector<YamlLine> lines;
    const QStringList rawLines = input.split(QLatin1Char('\n'));
    lines.reserve(rawLines.size());
    bool seenContent = false;
    bool seenDocEnd = false;
    for (int i = 0; i < rawLines.size(); ++i) {
        QString raw = rawLines.at(i);
        if (raw.endsWith(QLatin1Char('\r'))) raw.chop(1);
        const int ind = leadingSpaces(raw);
        const QString trimmed = raw.mid(ind);
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#'))) {
            lines.append(YamlLine{i + 1, ind, raw, QString()});
            continue;
        }
        if (trimmed == QLatin1String("---")) {
            if (seenContent) {
                docOut->error = zh("检测到多文档 YAML（第 %1 行），暂不支持树形语义视图，已回退为原始文本").arg(i + 1);
                return false;
            }
            lines.append(YamlLine{i + 1, ind, raw, QString()});
            continue;
        }
        if (trimmed == QLatin1String("...")) {
            seenDocEnd = true;
            lines.append(YamlLine{i + 1, ind, raw, QString()});
            continue;
        }
        if (seenDocEnd) {
            docOut->error = zh("YAML 文档结束符后存在多余内容（第 %1 行），已回退为原始文本").arg(i + 1);
            return false;
        }
        if (trimmed.startsWith(QLatin1Char('\t'))) {
            docOut->error = zh("YAML 第 %1 行使用制表符缩进，暂不支持树形语义视图，已回退为原始文本").arg(i + 1);
            return false;
        }
        seenContent = true;
        lines.append(YamlLine{i + 1, ind, raw, trimmed});
    }

    YamlParser parser;
    parser.lines = std::move(lines);
    Node root;
    if (!parser.parseBlock(0, &root, 0)) {
        docOut->error = !parser.error.isEmpty() ? parser.error : zh("YAML 解析失败，已回退为原始文本");
        return false;
    }
    while (parser.idx < parser.lines.size() && parser.lines.at(parser.idx).content.isEmpty()) {
        ++parser.idx;
    }
    if (parser.idx < parser.lines.size()) {
        docOut->error = zh("YAML 在第 %1 行存在无法解析的内容，已回退为原始文本")
                            .arg(parser.lines.at(parser.idx).lineNo);
        return false;
    }
    docOut->root = std::move(root);
    docOut->ok = true;
    return true;
}

bool serializeYamlDocument(const Document& doc, QString* out, QString* error)
{
    if (!out) return false;
    out->clear();
    out->reserve(1024);
    if (!emitYamlNode(doc.root, 0, true, 0, out, error)) return false;
    if (!out->endsWith(QLatin1Char('\n'))) out->append(QLatin1Char('\n'));
    return true;
}

static QString buildYamlSliceLabel(const QString& rawText, int index)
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
            kindVal = unquoteYamlKey(t.mid(5));
        } else if (ind == 0 && t == QLatin1String("metadata:")) {
            inMetadata = true;
            metadataIndent = ind;
        } else if (inMetadata) {
            if (ind <= metadataIndent) {
                inMetadata = false;
            } else if (t.startsWith(QLatin1String("name:"))) {
                nameVal = unquoteYamlKey(t.mid(5));
                inMetadata = false;
            }
        }
        if (!kindVal.isEmpty() && !nameVal.isEmpty()) break;
    }
    if (!kindVal.isEmpty() && !nameVal.isEmpty()) {
        return zh("文档 %1 · %2/%3").arg(index + 1).arg(kindVal, nameVal);
    }
    if (!kindVal.isEmpty()) {
        return zh("文档 %1 · %2").arg(index + 1).arg(kindVal);
    }
    return zh("文档 %1").arg(index + 1);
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
            // Trailing comment-only / blank lines after last `...` stay attached if needed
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

        // Track block scalar indentation so "---" inside `|` / `>` doesn't split documents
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
            // Skip placing the separator line itself inside rawText if we reconstruct with `---`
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

} // namespace semantic
