#include "structuredsemantic.h"

#include <QRegularExpression>
#include <QStringList>

#include <algorithm>

namespace semantic {

namespace {

inline QString zh(const char* s)
{
    return QString::fromUtf8(s);
}

struct TomlParser {
    const QString& src;
    qsizetype pos = 0;
    QString error;

    void skipSpaces()
    {
        while (pos < src.size() && (src.at(pos) == QLatin1Char(' ') || src.at(pos) == QLatin1Char('\t'))) {
            ++pos;
        }
    }

    void skipWsAndComments()
    {
        while (pos < src.size()) {
            const QChar c = src.at(pos);
            if (c == QLatin1Char(' ') || c == QLatin1Char('\t')
                || c == QLatin1Char('\n') || c == QLatin1Char('\r')) {
                ++pos;
            } else if (c == QLatin1Char('#')) {
                while (pos < src.size() && src.at(pos) != QLatin1Char('\n')) ++pos;
            } else {
                break;
            }
        }
    }

    bool parseBasicString(QString* out, bool multiline)
    {
        if (multiline) {
            if (QStringView(src).mid(pos, 3) != u"\"\"\"") return false;
            pos += 3;
            if (pos < src.size() && src.at(pos) == QLatin1Char('\r')) ++pos;
            if (pos < src.size() && src.at(pos) == QLatin1Char('\n')) ++pos;
        } else {
            if (pos >= src.size() || src.at(pos) != QLatin1Char('"')) return false;
            ++pos;
        }
        QString val;
        while (pos < src.size()) {
            if (multiline && QStringView(src).mid(pos, 3) == u"\"\"\"") {
                pos += 3;
                *out = val;
                return true;
            }
            const QChar c = src.at(pos++);
            if (!multiline && c == QLatin1Char('"')) {
                *out = val;
                return true;
            }
            if (c == QLatin1Char('\\') && pos < src.size()) {
                const QChar esc = src.at(pos++);
                if (multiline && (esc == QLatin1Char('\n') || esc == QLatin1Char('\r')
                                  || esc == QLatin1Char(' ') || esc == QLatin1Char('\t'))) {
                    while (pos < src.size() && (src.at(pos) == QLatin1Char(' ') || src.at(pos) == QLatin1Char('\t')
                                                || src.at(pos) == QLatin1Char('\r') || src.at(pos) == QLatin1Char('\n'))) {
                        ++pos;
                    }
                    continue;
                }
                switch (esc.unicode()) {
                case 'b': val.append(QLatin1Char('\b')); break;
                case 't': val.append(QLatin1Char('\t')); break;
                case 'n': val.append(QLatin1Char('\n')); break;
                case 'f': val.append(QLatin1Char('\f')); break;
                case 'r': val.append(QLatin1Char('\r')); break;
                case '"': val.append(QLatin1Char('"')); break;
                case '\\': val.append(QLatin1Char('\\')); break;
                case 'u':
                    if (pos + 4 <= src.size()) {
                        bool ok = false;
                        const ushort u = QStringView(src).mid(pos, 4).toUShort(&ok, 16);
                        if (ok) { val.append(QChar(u)); pos += 4; break; }
                    }
                    return false;
                case 'U':
                    if (pos + 8 <= src.size()) {
                        bool ok = false;
                        const uint u = QStringView(src).mid(pos, 8).toUInt(&ok, 16);
                        if (ok && u <= 0x10FFFFu && !(u >= 0xD800u && u <= 0xDFFFu)) {
                            val.append(QString::fromUcs4(reinterpret_cast<const char32_t*>(&u), 1));
                            pos += 8;
                            break;
                        }
                    }
                    return false;
                default:
                    return false;
                }
            } else {
                val.append(c);
            }
        }
        return false;
    }

    bool parseLiteralString(QString* out, bool multiline)
    {
        if (multiline) {
            if (QStringView(src).mid(pos, 3) != u"'''") return false;
            pos += 3;
            if (pos < src.size() && src.at(pos) == QLatin1Char('\r')) ++pos;
            if (pos < src.size() && src.at(pos) == QLatin1Char('\n')) ++pos;
        } else {
            if (pos >= src.size() || src.at(pos) != QLatin1Char('\'')) return false;
            ++pos;
        }
        const qsizetype start = pos;
        while (pos < src.size()) {
            if (multiline && QStringView(src).mid(pos, 3) == u"'''") {
                *out = src.mid(start, pos - start);
                pos += 3;
                return true;
            }
            if (!multiline && src.at(pos) == QLatin1Char('\'')) {
                *out = src.mid(start, pos - start);
                ++pos;
                return true;
            }
            ++pos;
        }
        return false;
    }

    bool parseKeyPart(QString* out)
    {
        skipSpaces();
        if (pos >= src.size()) return false;
        if (src.at(pos) == QLatin1Char('"')) return parseBasicString(out, false);
        if (src.at(pos) == QLatin1Char('\'')) return parseLiteralString(out, false);
        const qsizetype start = pos;
        while (pos < src.size()) {
            const QChar c = src.at(pos);
            if ((c >= QLatin1Char('A') && c <= QLatin1Char('Z'))
                || (c >= QLatin1Char('a') && c <= QLatin1Char('z'))
                || (c >= QLatin1Char('0') && c <= QLatin1Char('9'))
                || c == QLatin1Char('_') || c == QLatin1Char('-')) {
                ++pos;
            } else {
                break;
            }
        }
        if (pos == start) return false;
        *out = src.mid(start, pos - start);
        return true;
    }

    bool parseKeyPath(QStringList* out)
    {
        out->clear();
        QString part;
        if (!parseKeyPart(&part)) return false;
        out->append(part);
        while (true) {
            skipSpaces();
            if (pos < src.size() && src.at(pos) == QLatin1Char('.')) {
                ++pos;
                if (!parseKeyPart(&part)) return false;
                out->append(part);
            } else {
                break;
            }
        }
        return true;
    }

    static Node* ensureChildObject(Node* parent, const QString& key)
    {
        for (auto& e : parent->entries) {
            if (e.first == key) {
                if (e.second.kind == Node::Array && !e.second.children.isEmpty()
                    && e.second.children.last().kind == Node::Object) {
                    return &e.second.children.last();
                }
                return &e.second;
            }
        }
        Node obj;
        obj.kind = Node::Object;
        parent->entries.append({key, std::move(obj)});
        return &parent->entries.last().second;
    }

    static void assignKeyPath(Node* base, const QStringList& keyPath, Node&& value)
    {
        Node* cur = base;
        for (int i = 0; i + 1 < keyPath.size(); ++i) {
            cur = ensureChildObject(cur, keyPath.at(i));
            if (cur->kind != Node::Object) cur->kind = Node::Object;
        }
        const QString& leaf = keyPath.last();
        for (auto& e : cur->entries) {
            if (e.first == leaf) {
                e.second = std::move(value);
                return;
            }
        }
        cur->entries.append({leaf, std::move(value)});
    }

    bool parseValue(Node* out, int depth)
    {
        if (depth > kMaxSemanticDepth) {
            error = zh("TOML 嵌套层级过深，已回退为原始文本");
            return false;
        }
        skipSpaces();
        if (pos >= src.size()) return false;
        if (QStringView(src).mid(pos, 3) == u"\"\"\"") {
            out->kind = Node::String;
            out->multiline = true;
            return parseBasicString(&out->textVal, true);
        }
        if (QStringView(src).mid(pos, 3) == u"'''") {
            out->kind = Node::String;
            out->multiline = true;
            return parseLiteralString(&out->textVal, true);
        }
        const QChar c = src.at(pos);
        if (c == QLatin1Char('"')) {
            out->kind = Node::String;
            return parseBasicString(&out->textVal, false);
        }
        if (c == QLatin1Char('\'')) {
            out->kind = Node::String;
            return parseLiteralString(&out->textVal, false);
        }
        if (c == QLatin1Char('[')) {
            ++pos;
            out->kind = Node::Array;
            skipWsAndComments();
            if (pos < src.size() && src.at(pos) == QLatin1Char(']')) { ++pos; return true; }
            while (pos < src.size()) {
                skipWsAndComments();
                if (pos < src.size() && src.at(pos) == QLatin1Char(']')) { ++pos; return true; }
                Node item;
                if (!parseValue(&item, depth + 1)) return false;
                out->children.append(std::move(item));
                skipWsAndComments();
                if (pos < src.size() && src.at(pos) == QLatin1Char(',')) { ++pos; continue; }
                if (pos < src.size() && src.at(pos) == QLatin1Char(']')) { ++pos; return true; }
                return false;
            }
            return false;
        }
        if (c == QLatin1Char('{')) {
            ++pos;
            out->kind = Node::Object;
            skipSpaces();
            if (pos < src.size() && src.at(pos) == QLatin1Char('}')) { ++pos; return true; }
            while (pos < src.size()) {
                skipSpaces();
                if (pos < src.size() && src.at(pos) == QLatin1Char('}')) { ++pos; return true; }
                QStringList kp;
                if (!parseKeyPath(&kp)) return false;
                skipSpaces();
                if (pos >= src.size() || src.at(pos) != QLatin1Char('=')) return false;
                ++pos;
                Node v;
                if (!parseValue(&v, depth + 1)) return false;
                assignKeyPath(out, kp, std::move(v));
                skipSpaces();
                if (pos < src.size() && src.at(pos) == QLatin1Char(',')) { ++pos; continue; }
                if (pos < src.size() && src.at(pos) == QLatin1Char('}')) { ++pos; return true; }
                return false;
            }
            return false;
        }
        const qsizetype start = pos;
        while (pos < src.size()) {
            const QChar ch = src.at(pos);
            if (ch == QLatin1Char('\n') || ch == QLatin1Char('\r')
                || ch == QLatin1Char('#') || ch == QLatin1Char(',')
                || ch == QLatin1Char(']') || ch == QLatin1Char('}')) {
                break;
            }
            ++pos;
        }
        const QString token = src.mid(start, pos - start).trimmed();
        if (token.isEmpty()) return false;
        if (token == QLatin1String("true")) { out->kind = Node::Bool; out->boolVal = true; return true; }
        if (token == QLatin1String("false")) { out->kind = Node::Bool; out->boolVal = false; return true; }
        if (isSemanticNumberLexeme(token) || token == QLatin1String("inf") || token == QLatin1String("+inf")
            || token == QLatin1String("-inf") || token == QLatin1String("nan")
            || token == QLatin1String("+nan") || token == QLatin1String("-nan")) {
            out->kind = Node::Number;
            out->textVal = token;
            return true;
        }
        out->kind = Node::String;
        out->textVal = token;
        return true;
    }
};

QString tomlKeySegment(const QString& key)
{
    static const QRegularExpression kBareKey(QStringLiteral("^[A-Za-z0-9_-]+$"));
    return kBareKey.match(key).hasMatch() ? key : jsonEscape(key);
}

bool tomlInlineValue(const Node& node, int depth, QString* outVal, QString* err)
{
    if (depth > kMaxSemanticDepth) {
        if (err) *err = zh("TOML 嵌套层级过深，已回退为原始文本");
        return false;
    }
    switch (node.kind) {
    case Node::Bool: *outVal = node.boolVal ? QStringLiteral("true") : QStringLiteral("false"); return true;
    case Node::Number: *outVal = node.textVal.isEmpty() ? QStringLiteral("0") : node.textVal; return true;
    case Node::Null: *outVal = QStringLiteral("\"\""); return true;
    case Node::String: *outVal = jsonEscape(node.textVal); return true;
    case Node::Array: {
        QStringList parts;
        parts.reserve(node.children.size());
        for (const Node& item : node.children) {
            QString sub;
            if (!tomlInlineValue(item, depth + 1, &sub, err)) return false;
            parts.append(sub);
        }
        *outVal = QLatin1Char('[') + parts.join(QStringLiteral(", ")) + QLatin1Char(']');
        return true;
    }
    case Node::Object: {
        QVector<QPair<QString, Node>> entries = node.entries;
        std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
            return a.first < b.first;
        });
        QStringList parts;
        parts.reserve(entries.size());
        for (const auto& e : entries) {
            QString sub;
            if (!tomlInlineValue(e.second, depth + 1, &sub, err)) return false;
            parts.append(tomlKeySegment(e.first) + QStringLiteral(" = ") + sub);
        }
        *outVal = QStringLiteral("{ ") + parts.join(QStringLiteral(", ")) + QStringLiteral(" }");
        return true;
    }
    default:
        *outVal = jsonEscape(node.textVal);
        return true;
    }
}

bool isArrayOfTables(const Node& node)
{
    if (node.kind != Node::Array || node.children.isEmpty()) return false;
    for (const Node& item : node.children) {
        if (item.kind != Node::Object) return false;
    }
    return true;
}

bool emitTomlTable(const QString& tablePath,
                   const Node& obj,
                   int depth,
                   QString* out,
                   QString* err,
                   bool headerAlreadyEmitted = false)
{
    if (depth > kMaxSemanticDepth) {
        if (err) *err = zh("TOML 嵌套层级过深，已回退为原始文本");
        return false;
    }
    if (out->size() > kMaxSemanticOutputChars) {
        if (err) *err = zh("TOML 展开体积超过上限，已回退为原始文本");
        return false;
    }
    QVector<QPair<QString, Node>> scalars, tables, arrayTables;
    for (const auto& e : obj.entries) {
        if (e.second.kind == Node::Object) tables.append(e);
        else if (isArrayOfTables(e.second)) arrayTables.append(e);
        else scalars.append(e);
    }
    const auto byKey = [](const auto& a, const auto& b) { return a.first < b.first; };
    std::sort(scalars.begin(), scalars.end(), byKey);
    std::sort(tables.begin(), tables.end(), byKey);
    std::sort(arrayTables.begin(), arrayTables.end(), byKey);

    if (!headerAlreadyEmitted && !tablePath.isEmpty()
        && (!scalars.isEmpty() || (tables.isEmpty() && arrayTables.isEmpty()))) {
        if (!out->isEmpty()) out->append(QLatin1Char('\n'));
        out->append(QLatin1Char('[') + tablePath + QStringLiteral("]\n"));
    }
    for (const auto& kv : scalars) {
        QString valStr;
        if (!tomlInlineValue(kv.second, depth + 1, &valStr, err)) return false;
        out->append(tomlKeySegment(kv.first) + QStringLiteral(" = ") + valStr + QLatin1Char('\n'));
    }
    for (const auto& arr : arrayTables) {
        const QString fullPath = tablePath.isEmpty()
            ? tomlKeySegment(arr.first)
            : tablePath + QLatin1Char('.') + tomlKeySegment(arr.first);
        for (const Node& item : arr.second.children) {
            if (!out->isEmpty()) out->append(QLatin1Char('\n'));
            out->append(QStringLiteral("[[") + fullPath + QStringLiteral("]]\n"));
            if (!emitTomlTable(fullPath, item, depth + 1, out, err, true)) return false;
        }
    }
    for (const auto& tbl : tables) {
        const QString fullPath = tablePath.isEmpty()
            ? tomlKeySegment(tbl.first)
            : tablePath + QLatin1Char('.') + tomlKeySegment(tbl.first);
        if (!emitTomlTable(fullPath, tbl.second, depth + 1, out, err, false)) return false;
    }
    return true;
}

} // namespace

bool parseTomlDocument(const QString& input, Document* docOut)
{
    docOut->format = textcompare::StructuredFormat::Toml;
    docOut->ok = false;
    docOut->error.clear();
    if (input.size() > kMaxSemanticInputChars) {
        docOut->error = zh("文件超过 16 MiB，已回退为原始文本比较");
        return false;
    }

    TomlParser parser{input, 0, QString()};
    Node root;
    root.kind = Node::Object;
    Node* currentTable = &root;

    auto resolveTable = [&](const QStringList& kp, bool isArrayTable) -> Node* {
        Node* cur = &root;
        for (int i = 0; i + 1 < kp.size(); ++i) {
            cur = TomlParser::ensureChildObject(cur, kp.at(i));
            if (cur->kind != Node::Object) cur->kind = Node::Object;
        }
        const QString& last = kp.last();
        if (isArrayTable) {
            for (auto& e : cur->entries) {
                if (e.first == last) {
                    if (e.second.kind != Node::Array) {
                        e.second.kind = Node::Array;
                        e.second.children.clear();
                    }
                    Node item;
                    item.kind = Node::Object;
                    e.second.children.append(std::move(item));
                    return &e.second.children.last();
                }
            }
            Node arr;
            arr.kind = Node::Array;
            Node item;
            item.kind = Node::Object;
            arr.children.append(std::move(item));
            cur->entries.append({last, std::move(arr)});
            return &cur->entries.last().second.children.last();
        }
        return TomlParser::ensureChildObject(cur, last);
    };

    while (true) {
        parser.skipWsAndComments();
        if (parser.pos >= input.size()) break;
        if (input.at(parser.pos) == QLatin1Char('[')) {
            const bool isArr = (parser.pos + 1 < input.size() && input.at(parser.pos + 1) == QLatin1Char('['));
            parser.pos += isArr ? 2 : 1;
            QStringList kp;
            if (!parser.parseKeyPath(&kp)) {
                docOut->error = zh("TOML 表头解析失败（偏移 %1），已回退为原始文本").arg(parser.pos);
                return false;
            }
            parser.skipSpaces();
            if (isArr) {
                if (QStringView(input).mid(parser.pos, 2) != u"]]") {
                    docOut->error = zh("TOML 表数组缺少 ]]（偏移 %1），已回退为原始文本").arg(parser.pos);
                    return false;
                }
                parser.pos += 2;
            } else {
                if (parser.pos >= input.size() || input.at(parser.pos) != QLatin1Char(']')) {
                    docOut->error = zh("TOML 表头缺少 ]（偏移 %1），已回退为原始文本").arg(parser.pos);
                    return false;
                }
                ++parser.pos;
            }
            currentTable = resolveTable(kp, isArr);
            continue;
        }
        QStringList kp;
        if (!parser.parseKeyPath(&kp)) {
            docOut->error = zh("TOML 键名解析失败（偏移 %1），已回退为原始文本").arg(parser.pos);
            return false;
        }
        parser.skipSpaces();
        if (parser.pos >= input.size() || input.at(parser.pos) != QLatin1Char('=')) {
            docOut->error = zh("TOML 缺少等号 =（偏移 %1），已回退为原始文本").arg(parser.pos);
            return false;
        }
        ++parser.pos;
        Node val;
        if (!parser.parseValue(&val, 0)) {
            docOut->error = !parser.error.isEmpty()
                ? parser.error
                : zh("TOML 值解析失败（偏移 %1），已回退为原始文本").arg(parser.pos);
            return false;
        }
        TomlParser::assignKeyPath(currentTable, kp, std::move(val));
    }

    docOut->root = std::move(root);
    docOut->ok = true;
    return true;
}

bool serializeTomlDocument(const Document& doc, QString* out, QString* error)
{
    if (!out) return false;
    out->clear();
    out->reserve(1024);
    if (!emitTomlTable(QString(), doc.root, 0, out, error)) return false;
    if (!out->isEmpty() && !out->endsWith(QLatin1Char('\n'))) out->append(QLatin1Char('\n'));
    return true;
}

} // namespace semantic
