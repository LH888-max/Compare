#include "structuredsemantic.h"

#include <QHash>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <algorithm>

namespace semantic {

namespace {

inline QString zh(const char* s)
{
    return QString::fromUtf8(s);
}

struct JsoncParser {
    const QString& src;
    qsizetype pos = 0;
    QString error;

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
                    while (pos < n && src.at(pos) != QLatin1Char('\n') && src.at(pos) != QLatin1Char('\r')) {
                        ++pos;
                    }
                    continue;
                }
                if (c2 == QLatin1Char('*')) {
                    const qsizetype commentStart = pos;
                    pos += 2;
                    bool closed = false;
                    while (pos + 1 < n) {
                        if (src.at(pos) == QLatin1Char('*') && src.at(pos + 1) == QLatin1Char('/')) {
                            pos += 2;
                            closed = true;
                            break;
                        }
                        ++pos;
                    }
                    if (!closed) {
                        pos = commentStart;
                        error = zh("JSONC 存在未闭合的块注释 /*（偏移 %1）").arg(commentStart);
                        return false;
                    }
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
                *out = val;
                return true;
            }
            if (c == QLatin1Char('\\')) {
                if (pos >= n) return false;
                const QChar esc = src.at(pos++);
                switch (esc.unicode()) {
                case '"': val.append(QLatin1Char('"')); break;
                case '\\': val.append(QLatin1Char('\\')); break;
                case '/': val.append(QLatin1Char('/')); break;
                case 'b': val.append(QLatin1Char('\b')); break;
                case 'f': val.append(QLatin1Char('\f')); break;
                case 'n': val.append(QLatin1Char('\n')); break;
                case 'r': val.append(QLatin1Char('\r')); break;
                case 't': val.append(QLatin1Char('\t')); break;
                case 'u': {
                    if (pos + 4 > n) return false;
                    bool ok = false;
                    const ushort u = QStringView(src).mid(pos, 4).toUShort(&ok, 16);
                    if (!ok) return false;
                    val.append(QChar(u));
                    pos += 4;
                    break;
                }
                default:
                    return false;
                }
            } else if (c.unicode() < 0x20u) {
                return false;
            } else {
                val.append(c);
            }
        }
        return false;
    }

    bool parseNumber(QString* lexemeOut)
    {
        const qsizetype n = src.size();
        const qsizetype start = pos;
        if (pos < n && src.at(pos) == QLatin1Char('-')) ++pos;
        if (pos >= n) return false;
        if (src.at(pos) == QLatin1Char('0')) {
            ++pos;
        } else if (src.at(pos) >= QLatin1Char('1') && src.at(pos) <= QLatin1Char('9')) {
            while (pos < n && src.at(pos) >= QLatin1Char('0') && src.at(pos) <= QLatin1Char('9')) ++pos;
        } else {
            return false;
        }
        if (pos < n && src.at(pos) == QLatin1Char('.')) {
            ++pos;
            const qsizetype fracStart = pos;
            while (pos < n && src.at(pos) >= QLatin1Char('0') && src.at(pos) <= QLatin1Char('9')) ++pos;
            if (pos == fracStart) return false;
        }
        if (pos < n && (src.at(pos) == QLatin1Char('e') || src.at(pos) == QLatin1Char('E'))) {
            ++pos;
            if (pos < n && (src.at(pos) == QLatin1Char('+') || src.at(pos) == QLatin1Char('-'))) ++pos;
            const qsizetype expStart = pos;
            while (pos < n && src.at(pos) >= QLatin1Char('0') && src.at(pos) <= QLatin1Char('9')) ++pos;
            if (pos == expStart) return false;
        }
        *lexemeOut = src.mid(start, pos - start);
        return true;
    }

    bool parseValue(Node* out, int depth)
    {
        if (depth > kMaxSemanticDepth) {
            error = zh("JSON 嵌套层级过深，已回退为原始文本");
            return false;
        }
        if (!skipWsAndComments()) return false;
        const qsizetype n = src.size();
        if (pos >= n) return false;
        const QChar c = src.at(pos);
        if (c == QLatin1Char('{')) {
            ++pos;
            out->kind = Node::Object;
            if (!skipWsAndComments()) return false;
            if (pos < n && src.at(pos) == QLatin1Char('}')) { ++pos; return true; }
            while (pos < n) {
                if (!skipWsAndComments()) return false;
                if (pos < n && src.at(pos) == QLatin1Char('}')) { ++pos; return true; }
                QString key;
                if (!parseString(&key)) return false;
                if (!skipWsAndComments()) return false;
                if (pos >= n || src.at(pos) != QLatin1Char(':')) return false;
                ++pos;
                Node val;
                if (!parseValue(&val, depth + 1)) return false;
                out->entries.append({key, std::move(val)});
                if (!skipWsAndComments()) return false;
                if (pos < n && src.at(pos) == QLatin1Char(',')) { ++pos; continue; }
                if (pos < n && src.at(pos) == QLatin1Char('}')) { ++pos; return true; }
                return false;
            }
            return false;
        }
        if (c == QLatin1Char('[')) {
            ++pos;
            out->kind = Node::Array;
            if (!skipWsAndComments()) return false;
            if (pos < n && src.at(pos) == QLatin1Char(']')) { ++pos; return true; }
            while (pos < n) {
                if (!skipWsAndComments()) return false;
                if (pos < n && src.at(pos) == QLatin1Char(']')) { ++pos; return true; }
                Node item;
                if (!parseValue(&item, depth + 1)) return false;
                out->children.append(std::move(item));
                if (!skipWsAndComments()) return false;
                if (pos < n && src.at(pos) == QLatin1Char(',')) { ++pos; continue; }
                if (pos < n && src.at(pos) == QLatin1Char(']')) { ++pos; return true; }
                return false;
            }
            return false;
        }
        if (c == QLatin1Char('"')) {
            out->kind = Node::String;
            return parseString(&out->textVal);
        }
        if (c == QLatin1Char('t') && QStringView(src).mid(pos, 4) == u"true") {
            pos += 4;
            out->kind = Node::Bool;
            out->boolVal = true;
            return true;
        }
        if (c == QLatin1Char('f') && QStringView(src).mid(pos, 5) == u"false") {
            pos += 5;
            out->kind = Node::Bool;
            out->boolVal = false;
            return true;
        }
        if (c == QLatin1Char('n') && QStringView(src).mid(pos, 4) == u"null") {
            pos += 4;
            out->kind = Node::Null;
            return true;
        }
        if (c == QLatin1Char('-') || (c >= QLatin1Char('0') && c <= QLatin1Char('9'))) {
            out->kind = Node::Number;
            return parseNumber(&out->textVal);
        }
        return false;
    }
};

void dedupObjectEntries(Node* node)
{
    if (node->kind != Node::Object) return;
    QHash<QString, int> lastIdx;
    lastIdx.reserve(node->entries.size());
    for (int i = 0; i < node->entries.size(); ++i) {
        lastIdx.insert(node->entries.at(i).first, i);
    }
    if (lastIdx.size() == node->entries.size()) {
        for (auto& e : node->entries) dedupObjectEntries(&e.second);
        return;
    }
    QVector<int> keep;
    keep.reserve(lastIdx.size());
    for (int i = 0; i < node->entries.size(); ++i) {
        if (lastIdx.value(node->entries.at(i).first) == i) keep.append(i);
    }
    QVector<QPair<QString, Node>> next;
    next.reserve(keep.size());
    for (int idx : keep) {
        dedupObjectEntries(&node->entries[idx].second);
        next.append(std::move(node->entries[idx]));
    }
    node->entries = std::move(next);
}

bool formatJsonNode(const Node& node, int indent, int depth, QString* out, QString* errorOut)
{
    if (depth > kMaxSemanticDepth) {
        if (errorOut) *errorOut = zh("JSON 嵌套层级过深，已回退为原始文本");
        return false;
    }
    if (out->size() > kMaxSemanticOutputChars) {
        if (errorOut) *errorOut = zh("JSON 展开体积超过上限，已回退为原始文本");
        return false;
    }
    switch (node.kind) {
    case Node::Object: {
        if (node.entries.isEmpty()) {
            out->append(QLatin1String("{}"));
            return true;
        }
        QHash<QString, int> lastIdx;
        lastIdx.reserve(node.entries.size());
        for (int i = 0; i < node.entries.size(); ++i) {
            lastIdx.insert(node.entries.at(i).first, i);
        }
        QVector<int> order;
        order.reserve(lastIdx.size());
        for (auto it = lastIdx.constBegin(); it != lastIdx.constEnd(); ++it) {
            order.append(it.value());
        }
        std::sort(order.begin(), order.end(), [&](int a, int b) {
            return node.entries.at(a).first < node.entries.at(b).first;
        });
        out->append(QLatin1String("{\n"));
        const QString childPad(indent + 2, QLatin1Char(' '));
        for (int i = 0; i < order.size(); ++i) {
            const auto& entry = node.entries.at(order.at(i));
            out->append(childPad);
            out->append(jsonEscape(entry.first));
            out->append(QLatin1String(": "));
            if (!formatJsonNode(entry.second, indent + 2, depth + 1, out, errorOut)) return false;
            if (i + 1 < order.size()) out->append(QLatin1Char(','));
            out->append(QLatin1Char('\n'));
        }
        out->append(QString(indent, QLatin1Char(' ')));
        out->append(QLatin1Char('}'));
        return true;
    }
    case Node::Array: {
        if (node.children.isEmpty()) {
            out->append(QLatin1String("[]"));
            return true;
        }
        out->append(QLatin1String("[\n"));
        const QString childPad(indent + 2, QLatin1Char(' '));
        for (int i = 0; i < node.children.size(); ++i) {
            out->append(childPad);
            if (!formatJsonNode(node.children.at(i), indent + 2, depth + 1, out, errorOut)) return false;
            if (i + 1 < node.children.size()) out->append(QLatin1Char(','));
            out->append(QLatin1Char('\n'));
        }
        out->append(QString(indent, QLatin1Char(' ')));
        out->append(QLatin1Char(']'));
        return true;
    }
    case Node::String:
        out->append(jsonEscape(node.textVal));
        return true;
    case Node::Bool:
        out->append(node.boolVal ? QLatin1String("true") : QLatin1String("false"));
        return true;
    case Node::Null:
        out->append(QLatin1String("null"));
        return true;
    case Node::Number:
        out->append(node.textVal.isEmpty() ? QStringLiteral("0") : node.textVal);
        return true;
    default:
        out->append(jsonEscape(node.textVal));
        return true;
    }
}

bool writeXmlNode(const Node& node, QXmlStreamWriter* writer, int depth, QString* errorOut)
{
    if (depth > kMaxSemanticDepth) {
        if (errorOut) *errorOut = zh("XML 嵌套层级过深，已回退为原始文本");
        return false;
    }
    switch (node.kind) {
    case Node::XmlElement: {
        writer->writeStartElement(node.key);
        auto ns = node.xmlNsDecls;
        std::sort(ns.begin(), ns.end());
        for (const auto& pair : ns) {
            if (pair.first.isEmpty()) {
                writer->writeDefaultNamespace(pair.second);
            } else {
                writer->writeNamespace(pair.second, pair.first);
            }
        }
        auto attrs = node.xmlAttrs;
        std::sort(attrs.begin(), attrs.end());
        for (const auto& pair : attrs) {
            writer->writeAttribute(pair.first, pair.second);
        }
        for (const Node& child : node.children) {
            if (!writeXmlNode(child, writer, depth + 1, errorOut)) return false;
        }
        writer->writeEndElement();
        return true;
    }
    case Node::XmlText:
        writer->writeCharacters(node.textVal);
        return true;
    case Node::XmlCData:
        writer->writeCDATA(node.textVal);
        return true;
    case Node::XmlComment:
        writer->writeComment(node.textVal);
        return true;
    case Node::XmlPI:
        writer->writeProcessingInstruction(node.key, node.textVal);
        return true;
    case Node::XmlDtd:
        writer->writeDTD(node.textVal.trimmed());
        return true;
    default:
        if (!node.textVal.isEmpty()) writer->writeCharacters(node.textVal);
        return true;
    }
}

} // namespace

QString jsonEscape(const QString& s)
{
    QString out;
    out.reserve(s.size() + 2);
    out.append(QLatin1Char('"'));
    for (const QChar ch : s) {
        switch (ch.unicode()) {
        case '"': out.append(QLatin1String("\\\"")); break;
        case '\\': out.append(QLatin1String("\\\\")); break;
        case '\b': out.append(QLatin1String("\\b")); break;
        case '\f': out.append(QLatin1String("\\f")); break;
        case '\n': out.append(QLatin1String("\\n")); break;
        case '\r': out.append(QLatin1String("\\r")); break;
        case '\t': out.append(QLatin1String("\\t")); break;
        default:
            if (ch.unicode() < 0x20) {
                out.append(QStringLiteral("\\u%1").arg(ch.unicode(), 4, 16, QLatin1Char('0')));
            } else {
                out.append(ch);
            }
            break;
        }
    }
    out.append(QLatin1Char('"'));
    return out;
}

bool parseJsonDocument(const QString& input, Document* docOut)
{
    docOut->format = textcompare::StructuredFormat::Json;
    docOut->ok = false;
    docOut->error.clear();
    if (input.size() > kMaxSemanticInputChars) {
        docOut->error = zh("文件超过 16 MiB，已回退为原始文本比较");
        return false;
    }
    JsoncParser parser{input, 0, QString()};
    Node root;
    const bool parsed = parser.parseValue(&root, 0);
    const bool tailOk = parsed && parser.skipWsAndComments();
    if (!tailOk || parser.pos < input.size()
        || (root.kind != Node::Object && root.kind != Node::Array)) {
        docOut->error = !parser.error.isEmpty()
            ? parser.error
            : zh("JSON 解析失败（偏移 %1），已回退为原始文本").arg(parser.pos);
        return false;
    }
    dedupObjectEntries(&root);
    docOut->root = std::move(root);
    docOut->ok = true;
    return true;
}

bool serializeJsonDocument(const Document& doc, QString* out, QString* error)
{
    if (!out) return false;
    out->clear();
    out->reserve(1024);
    if (!formatJsonNode(doc.root, 0, 0, out, error)) return false;
    out->append(QLatin1Char('\n'));
    return true;
}

bool parseXmlDocument(const QString& input, Document* docOut)
{
    docOut->format = textcompare::StructuredFormat::Xml;
    docOut->ok = false;
    docOut->error.clear();
    docOut->hasXmlDecl = false;
    docOut->xmlVersion.clear();
    docOut->xmlStandalone = false;
    if (input.size() > kMaxSemanticInputChars) {
        docOut->error = zh("文件超过 16 MiB，已回退为原始文本比较");
        return false;
    }

    QXmlStreamReader reader(input);
    Node docRoot;
    docRoot.kind = Node::XmlElement;
    docRoot.key = QStringLiteral("#document");

    int depth = 0;

    // Keep track of indices inside parents instead of raw pointers because QVector reallocates
    QVector<int> pathIdx;

    auto currentParent = [&]() -> Node* {
        Node* cur = &docRoot;
        for (int idx : pathIdx) {
            cur = &cur->children[idx];
        }
        return cur;
    };

    while (!reader.atEnd()) {
        const QXmlStreamReader::TokenType token = reader.readNext();
        switch (token) {
        case QXmlStreamReader::StartDocument:
            if (!reader.documentVersion().isEmpty()) {
                docOut->hasXmlDecl = true;
                docOut->xmlVersion = reader.documentVersion().toString();
                docOut->xmlStandalone = reader.isStandaloneDocument();
            }
            break;
        case QXmlStreamReader::EndDocument:
            break;
        case QXmlStreamReader::StartElement: {
            ++depth;
            if (depth > kMaxSemanticDepth) {
                docOut->error = zh("XML 嵌套层级过深，已回退为原始文本");
                return false;
            }
            Node elem;
            elem.kind = Node::XmlElement;
            elem.key = reader.qualifiedName().toString();
            const QXmlStreamNamespaceDeclarations ns = reader.namespaceDeclarations();
            elem.xmlNsDecls.reserve(ns.size());
            for (const QXmlStreamNamespaceDeclaration& decl : ns) {
                elem.xmlNsDecls.append({decl.prefix().toString(), decl.namespaceUri().toString()});
            }
            std::sort(elem.xmlNsDecls.begin(), elem.xmlNsDecls.end());
            const QXmlStreamAttributes attrs = reader.attributes();
            elem.xmlAttrs.reserve(attrs.size());
            for (const QXmlStreamAttribute& attr : attrs) {
                elem.xmlAttrs.append({attr.qualifiedName().toString(), attr.value().toString()});
            }
            std::sort(elem.xmlAttrs.begin(), elem.xmlAttrs.end());
            Node* parent = currentParent();
            const int newIdx = parent->children.size();
            parent->children.append(std::move(elem));
            pathIdx.append(newIdx);
            break;
        }
        case QXmlStreamReader::EndElement: {
            Node* finished = currentParent();
            bool hasElemChild = false;
            bool hasNonWsText = false;
            for (const Node& ch : finished->children) {
                if (ch.kind == Node::XmlElement) hasElemChild = true;
                else if (ch.kind == Node::XmlText && !ch.textVal.trimmed().isEmpty()) hasNonWsText = true;
                else if (ch.kind == Node::XmlCData) hasNonWsText = true;
            }
            if (hasElemChild && hasNonWsText) {
                // Mixed content: keep significant inline spaces around elements, drop pure indentation newlines
                QVector<Node> cleaned;
                cleaned.reserve(finished->children.size());
                for (Node& ch : finished->children) {
                    if (ch.kind == Node::XmlText) {
                        const bool wsOnly = ch.textVal.trimmed().isEmpty();
                        if (wsOnly && (ch.textVal.contains(QLatin1Char('\n')) || ch.textVal.contains(QLatin1Char('\r')))) {
                            continue;
                        }
                        if (!wsOnly) {
                            const bool leadSp = ch.textVal.at(0).isSpace();
                            const bool trailSp = ch.textVal.at(ch.textVal.size() - 1).isSpace();
                            QString t = ch.textVal.trimmed();
                            if (leadSp) t.prepend(QLatin1Char(' '));
                            if (trailSp) t.append(QLatin1Char(' '));
                            ch.textVal = t;
                        }
                    }
                    cleaned.append(std::move(ch));
                }
                finished->children = std::move(cleaned);
            } else {
                QVector<Node> cleaned;
                cleaned.reserve(finished->children.size());
                for (Node& ch : finished->children) {
                    if (ch.kind == Node::XmlText) {
                        const QString t = ch.textVal.trimmed();
                        if (t.isEmpty()) continue;
                        ch.textVal = t;
                    }
                    cleaned.append(std::move(ch));
                }
                finished->children = std::move(cleaned);
            }
            if (!pathIdx.isEmpty()) pathIdx.removeLast();
            if (depth > 0) --depth;
            break;
        }
        case QXmlStreamReader::Characters:
            if (reader.isCDATA()) {
                Node cd;
                cd.kind = Node::XmlCData;
                cd.textVal = reader.text().toString();
                currentParent()->children.append(std::move(cd));
            } else {
                const QString rawTxt = reader.text().toString();
                if (!rawTxt.isEmpty()) {
                    Node txt;
                    txt.kind = Node::XmlText;
                    txt.textVal = rawTxt;
                    currentParent()->children.append(std::move(txt));
                }
            }
            break;
        case QXmlStreamReader::Comment: {
            Node cm;
            cm.kind = Node::XmlComment;
            cm.textVal = reader.text().toString().trimmed();
            currentParent()->children.append(std::move(cm));
            break;
        }
        case QXmlStreamReader::ProcessingInstruction: {
            Node pi;
            pi.kind = Node::XmlPI;
            pi.key = reader.processingInstructionTarget().toString();
            pi.textVal = reader.processingInstructionData().toString();
            currentParent()->children.append(std::move(pi));
            break;
        }
        case QXmlStreamReader::DTD: {
            Node dtd;
            dtd.kind = Node::XmlDtd;
            dtd.textVal = reader.text().toString().trimmed();
            currentParent()->children.append(std::move(dtd));
            break;
        }
        default:
            break;
        }
    }
    if (reader.hasError()) {
        docOut->error = zh("XML 解析失败（第 %1 行第 %2 列），已回退为原始文本")
                            .arg(reader.lineNumber())
                            .arg(reader.columnNumber());
        return false;
    }
    docOut->root = std::move(docRoot);
    docOut->ok = true;
    return true;
}

bool serializeXmlDocument(const Document& doc, QString* out, QString* error)
{
    if (!out) return false;
    out->clear();
    out->reserve(1024);
    QXmlStreamWriter writer(out);
    writer.setAutoFormatting(true);
    writer.setAutoFormattingIndent(2);
    if (doc.hasXmlDecl && !doc.xmlVersion.isEmpty()) {
        writer.writeStartDocument(doc.xmlVersion, doc.xmlStandalone);
    }
    if (doc.root.kind == Node::XmlElement && doc.root.key == QLatin1String("#document")) {
        for (const Node& child : doc.root.children) {
            if (!writeXmlNode(child, &writer, 0, error)) return false;
            if (out->size() > kMaxSemanticOutputChars) {
                if (error) *error = zh("XML 展开体积超过上限，已回退为原始文本");
                return false;
            }
        }
    } else {
        if (!writeXmlNode(doc.root, &writer, 0, error)) return false;
    }
    if (doc.hasXmlDecl && !doc.xmlVersion.isEmpty()) {
        writer.writeEndDocument();
    }
    if (writer.hasError()) {
        if (error) *error = zh("XML 序列化失败，已取消写入。");
        return false;
    }
    if (!out->endsWith(QLatin1Char('\n'))) out->append(QLatin1Char('\n'));
    return true;
}

bool parseIniDocument(const QString& input, Document* docOut)
{
    docOut->format = textcompare::StructuredFormat::Ini;
    docOut->ok = false;
    docOut->error.clear();
    if (input.size() > kMaxSemanticInputChars) {
        docOut->error = zh("文件超过 16 MiB，已回退为原始文本比较");
        return false;
    }
    Node root;
    root.kind = Node::Object;

    QHash<QString, int> sectionIndex;
    auto ensureSection = [&](const QString& name) -> int {
        const QString key = name.toLower();
        auto it = sectionIndex.constFind(key);
        if (it != sectionIndex.constEnd()) return it.value();
        const int idx = root.entries.size();
        Node secNode;
        secNode.kind = Node::Object;
        root.entries.append({name, std::move(secNode)});
        sectionIndex.insert(key, idx);
        return idx;
    };

    auto stripIniInlineComment = [](const QString& valuePart) -> QString {
        bool inSingle = false;
        bool inDouble = false;
        for (int i = 0; i < valuePart.size(); ++i) {
            const QChar c = valuePart.at(i);
            if (inSingle) {
                if (c == QLatin1Char('\'')) inSingle = false;
                continue;
            }
            if (inDouble) {
                if (c == QLatin1Char('\\')) { ++i; continue; }
                if (c == QLatin1Char('"')) inDouble = false;
                continue;
            }
            if (c == QLatin1Char('\'')) inSingle = true;
            else if (c == QLatin1Char('"')) inDouble = true;
            else if ((c == QLatin1Char(';') || c == QLatin1Char('#'))
                     && i > 0 && (valuePart.at(i - 1) == QLatin1Char(' ')
                                  || valuePart.at(i - 1) == QLatin1Char('\t'))) {
                return valuePart.left(i).trimmed();
            }
        }
        return valuePart.trimmed();
    };

    int currentSecIdx = -1;
    const QStringList lines = input.split(QLatin1Char('\n'));
    for (int lineIdx = 0; lineIdx < lines.size(); ++lineIdx) {
        QString line = lines.at(lineIdx);
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char(';')) || trimmed.startsWith(QLatin1Char('#'))) {
            continue;
        }
        if (trimmed.startsWith(QLatin1Char('['))) {
            const int closeBracket = trimmed.indexOf(QLatin1Char(']'));
            if (closeBracket < 0) {
                docOut->error = zh("INI 第 %1 行节标题缺少右方括号 ]，已回退为原始文本").arg(lineIdx + 1);
                return false;
            }
            const QString trailing = stripIniInlineComment(trimmed.mid(closeBracket + 1));
            if (trailing.isEmpty()) {
                const QString secName = trimmed.mid(1, closeBracket - 1).trimmed();
                currentSecIdx = ensureSection(secName);
                continue;
            }
        }
        const int eqPos = trimmed.indexOf(QLatin1Char('='));
        QString k;
        Node val;
        if (eqPos > 0) {
            k = trimmed.left(eqPos).trimmed();
            val.kind = Node::String;
            val.textVal = stripIniInlineComment(trimmed.mid(eqPos + 1));
        } else {
            k = stripIniInlineComment(trimmed);
            val.kind = Node::Null;
        }
        if (currentSecIdx >= 0) {
            root.entries[currentSecIdx].second.entries.append({k, std::move(val)});
        } else {
            root.entries.append({k, std::move(val)});
        }
    }
    docOut->root = std::move(root);
    docOut->ok = true;
    return true;
}

bool serializeIniDocument(const Document& doc, QString* out, QString* error)
{
    Q_UNUSED(error);
    if (!out) return false;
    out->clear();
    out->reserve(512);

    QVector<QPair<QString, Node>> globals;
    QVector<QPair<QString, Node>> sections;
    for (const auto& entry : doc.root.entries) {
        if (entry.second.kind == Node::Object) {
            sections.append(entry);
        } else {
            globals.append(entry);
        }
    }
    const auto ciLess = [](const QPair<QString, Node>& a, const QPair<QString, Node>& b) {
        const int cmp = QString::compare(a.first, b.first, Qt::CaseInsensitive);
        return cmp != 0 ? (cmp < 0) : (a.first < b.first);
    };
    std::stable_sort(globals.begin(), globals.end(), ciLess);
    std::stable_sort(sections.begin(), sections.end(), ciLess);

    auto emitKv = [&](const QString& k, const Node& v) {
        if (v.kind == Node::Null && !k.contains(QLatin1Char('='))) {
            out->append(k);
            out->append(QLatin1Char('\n'));
        } else {
            out->append(k);
            out->append(QLatin1String(" = "));
            switch (v.kind) {
            case Node::Bool: out->append(v.boolVal ? QLatin1String("true") : QLatin1String("false")); break;
            case Node::Number: out->append(v.textVal); break;
            case Node::Null: break;
            default: out->append(v.textVal); break;
            }
            out->append(QLatin1Char('\n'));
        }
    };

    bool firstBlock = true;
    if (!globals.isEmpty()) {
        firstBlock = false;
        for (const auto& kv : globals) emitKv(kv.first, kv.second);
    }
    for (auto& sec : sections) {
        if (!firstBlock) out->append(QLatin1Char('\n'));
        firstBlock = false;
        out->append(QLatin1Char('['));
        out->append(sec.first);
        out->append(QLatin1String("]\n"));
        std::stable_sort(sec.second.entries.begin(), sec.second.entries.end(), ciLess);
        for (const auto& kv : sec.second.entries) emitKv(kv.first, kv.second);
    }
    return true;
}

} // namespace semantic
