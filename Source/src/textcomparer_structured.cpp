#include "textcomparer_internal.h"
#include "document_extractor.h"
#include "externalconverter.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIODevice>
#include <QPair>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <algorithm>
#include <cctype>
#include <cstring>

namespace textcompare {

using detail::text;

QString structuredFormatKey(StructuredFormat format)
{
    switch (format) {
    case StructuredFormat::None:
        return QStringLiteral("none");
    case StructuredFormat::Auto:
        return QStringLiteral("auto");
    case StructuredFormat::Json:
        return QStringLiteral("json");
    case StructuredFormat::Xml:
        return QStringLiteral("xml");
    case StructuredFormat::Ini:
        return QStringLiteral("ini");
    }
    return QStringLiteral("none");
}

StructuredFormat parseStructuredFormat(const QString& key, bool* ok)
{
    const QString lowered = key.trimmed().toLower();
    if (ok) *ok = true;
    if (lowered.isEmpty() || lowered == QLatin1String("none") || lowered == QLatin1String("off")) {
        return StructuredFormat::None;
    }
    if (lowered == QLatin1String("auto")) return StructuredFormat::Auto;
    if (lowered == QLatin1String("json")) return StructuredFormat::Json;
    if (lowered == QLatin1String("xml")) return StructuredFormat::Xml;
    if (lowered == QLatin1String("ini")) return StructuredFormat::Ini;
    if (ok) *ok = false;
    return StructuredFormat::None;
}

QString structuredFormatLabel(StructuredFormat format)
{
    switch (format) {
    case StructuredFormat::None:
        return text("关闭");
    case StructuredFormat::Auto:
        return text("自动 (JSON/XML/INI)");
    case StructuredFormat::Json:
        return text("JSON 规范化");
    case StructuredFormat::Xml:
        return text("XML 规范化");
    case StructuredFormat::Ini:
        return text("INI 规范化");
    }
    return text("关闭");
}

StructuredFormat detectStructuredFormat(const QString& path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == QLatin1String("json") || ext == QLatin1String("jsonc")) {
        return StructuredFormat::Json;
    }
    if (ext == QLatin1String("xml") || ext == QLatin1String("xhtml")
        || ext == QLatin1String("svg") || ext == QLatin1String("xaml")
        || ext == QLatin1String("csproj") || ext == QLatin1String("vcxproj")
        || ext == QLatin1String("plist") || ext == QLatin1String("config")) {
        return StructuredFormat::Xml;
    }
    if (ext == QLatin1String("ini") || ext == QLatin1String("cfg")
        || ext == QLatin1String("conf") || ext == QLatin1String("inf")
        || ext == QLatin1String("desktop")) {
        return StructuredFormat::Ini;
    }
    return StructuredFormat::None;
}

namespace {

constexpr int kMaxStructuredInputChars = 16 * 1024 * 1024;
constexpr int kMaxStructuredOutputChars = 32 * 1024 * 1024;
constexpr int kMaxStructuredDepth = 128;

QString jsonEscapeString(const QString& s)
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

struct JsonNode {
    enum Kind { Null, Bool, Number, String, Array, Object } kind = Null;
    bool boolVal = false;
    QString textVal; // exact lossless number lexeme OR decoded string
    QVector<JsonNode> arrayItems;
    QVector<QPair<QString, JsonNode>> objectEntries;
};

struct JsoncParser {
    const QString& src;
    qsizetype pos = 0;
    QString error;

    void skipWsAndComments()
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
                    pos += 2;
                    while (pos + 1 < n && !(src.at(pos) == QLatin1Char('*') && src.at(pos + 1) == QLatin1Char('/'))) {
                        ++pos;
                    }
                    pos = (pos + 1 < n) ? (pos + 2) : n;
                    continue;
                }
            }
            break;
        }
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

    bool parseValue(JsonNode* out, int depth)
    {
        if (depth > kMaxStructuredDepth) {
            error = text("JSON 嵌套层级过深，已回退为原始文本");
            return false;
        }
        skipWsAndComments();
        const qsizetype n = src.size();
        if (pos >= n) return false;
        const QChar c = src.at(pos);
        if (c == QLatin1Char('{')) {
            ++pos;
            out->kind = JsonNode::Object;
            skipWsAndComments();
            if (pos < n && src.at(pos) == QLatin1Char('}')) { ++pos; return true; }
            while (pos < n) {
                skipWsAndComments();
                if (pos < n && src.at(pos) == QLatin1Char('}')) { ++pos; return true; } // trailing comma
                QString key;
                if (!parseString(&key)) return false;
                skipWsAndComments();
                if (pos >= n || src.at(pos) != QLatin1Char(':')) return false;
                ++pos;
                JsonNode val;
                if (!parseValue(&val, depth + 1)) return false;
                out->objectEntries.append({key, std::move(val)});
                skipWsAndComments();
                if (pos < n && src.at(pos) == QLatin1Char(',')) { ++pos; continue; }
                if (pos < n && src.at(pos) == QLatin1Char('}')) { ++pos; return true; }
                return false;
            }
            return false;
        }
        if (c == QLatin1Char('[')) {
            ++pos;
            out->kind = JsonNode::Array;
            skipWsAndComments();
            if (pos < n && src.at(pos) == QLatin1Char(']')) { ++pos; return true; }
            while (pos < n) {
                skipWsAndComments();
                if (pos < n && src.at(pos) == QLatin1Char(']')) { ++pos; return true; } // trailing comma
                JsonNode item;
                if (!parseValue(&item, depth + 1)) return false;
                out->arrayItems.append(std::move(item));
                skipWsAndComments();
                if (pos < n && src.at(pos) == QLatin1Char(',')) { ++pos; continue; }
                if (pos < n && src.at(pos) == QLatin1Char(']')) { ++pos; return true; }
                return false;
            }
            return false;
        }
        if (c == QLatin1Char('"')) {
            out->kind = JsonNode::String;
            return parseString(&out->textVal);
        }
        if (c == QLatin1Char('t') && QStringView(src).mid(pos, 4) == u"true") {
            pos += 4; out->kind = JsonNode::Bool; out->boolVal = true; return true;
        }
        if (c == QLatin1Char('f') && QStringView(src).mid(pos, 5) == u"false") {
            pos += 5; out->kind = JsonNode::Bool; out->boolVal = false; return true;
        }
        if (c == QLatin1Char('n') && QStringView(src).mid(pos, 4) == u"null") {
            pos += 4; out->kind = JsonNode::Null; return true;
        }
        if (c == QLatin1Char('-') || (c >= QLatin1Char('0') && c <= QLatin1Char('9'))) {
            out->kind = JsonNode::Number;
            return parseNumber(&out->textVal);
        }
        return false;
    }
};

bool formatJsonNode(const JsonNode& node, int indent, int depth, QString* out, QString* warningOut)
{
    if (depth > kMaxStructuredDepth) {
        if (warningOut) *warningOut = text("JSON 嵌套层级过深，已回退为原始文本");
        return false;
    }
    if (out->size() > kMaxStructuredOutputChars) {
        if (warningOut) *warningOut = text("JSON 展开体积超过上限，已回退为原始文本");
        return false;
    }
    switch (node.kind) {
    case JsonNode::Object: {
        if (node.objectEntries.isEmpty()) {
            out->append(QLatin1String("{}"));
            return true;
        }
        // Deduplicate keys (last wins, matching JSON semantics) and sort canonically
        QHash<QString, int> lastIdx;
        lastIdx.reserve(node.objectEntries.size());
        for (int i = 0; i < node.objectEntries.size(); ++i) {
            lastIdx.insert(node.objectEntries.at(i).first, i);
        }
        QVector<int> order;
        order.reserve(lastIdx.size());
        for (auto it = lastIdx.constBegin(); it != lastIdx.constEnd(); ++it) {
            order.append(it.value());
        }
        std::sort(order.begin(), order.end(), [&](int a, int b) {
            return node.objectEntries.at(a).first < node.objectEntries.at(b).first;
        });
        out->append(QLatin1String("{\n"));
        const QString childPad(indent + 2, QLatin1Char(' '));
        for (int i = 0; i < order.size(); ++i) {
            const auto& entry = node.objectEntries.at(order.at(i));
            out->append(childPad);
            out->append(jsonEscapeString(entry.first));
            out->append(QLatin1String(": "));
            if (!formatJsonNode(entry.second, indent + 2, depth + 1, out, warningOut)) return false;
            if (i + 1 < order.size()) out->append(QLatin1Char(','));
            out->append(QLatin1Char('\n'));
        }
        out->append(QString(indent, QLatin1Char(' ')));
        out->append(QLatin1Char('}'));
        return true;
    }
    case JsonNode::Array: {
        if (node.arrayItems.isEmpty()) {
            out->append(QLatin1String("[]"));
            return true;
        }
        out->append(QLatin1String("[\n"));
        const QString childPad(indent + 2, QLatin1Char(' '));
        for (int i = 0; i < node.arrayItems.size(); ++i) {
            out->append(childPad);
            if (!formatJsonNode(node.arrayItems.at(i), indent + 2, depth + 1, out, warningOut)) return false;
            if (i + 1 < node.arrayItems.size()) out->append(QLatin1Char(','));
            out->append(QLatin1Char('\n'));
        }
        out->append(QString(indent, QLatin1Char(' ')));
        out->append(QLatin1Char(']'));
        return true;
    }
    case JsonNode::String:
        out->append(jsonEscapeString(node.textVal));
        return true;
    case JsonNode::Bool:
        out->append(node.boolVal ? QLatin1String("true") : QLatin1String("false"));
        return true;
    case JsonNode::Null:
        out->append(QLatin1String("null"));
        return true;
    case JsonNode::Number:
        out->append(node.textVal);
        return true;
    }
    return true;
}

bool canonicalizeJson(const QString& input, QString* formattedOut, QString* warningOut)
{
    JsoncParser parser{input, 0, QString()};
    JsonNode root;
    const bool parsed = parser.parseValue(&root, 0);
    if (parsed) parser.skipWsAndComments();
    if (!parsed || parser.pos < input.size()
        || (root.kind != JsonNode::Object && root.kind != JsonNode::Array)) {
        if (warningOut) {
            *warningOut = !parser.error.isEmpty()
                ? parser.error
                : text("JSON 解析失败（偏移 %1），已回退为原始文本").arg(parser.pos);
        }
        return false;
    }
    QString out;
    out.reserve(input.size() + 256);
    if (!formatJsonNode(root, 0, 0, &out, warningOut)) return false;
    out.append(QLatin1Char('\n'));
    *formattedOut = out;
    return true;
}

bool canonicalizeXml(const QString& input, QString* formattedOut, QString* warningOut)
{
    QXmlStreamReader reader(input);
    QString out;
    out.reserve(input.size() + 256);
    QXmlStreamWriter writer(&out);
    writer.setAutoFormatting(true);
    writer.setAutoFormattingIndent(2);

    int depth = 0;
    while (!reader.atEnd()) {
        const QXmlStreamReader::TokenType token = reader.readNext();
        if (out.size() > kMaxStructuredOutputChars) {
            if (warningOut) *warningOut = text("XML 展开体积超过上限，已回退为原始文本");
            return false;
        }
        switch (token) {
        case QXmlStreamReader::StartDocument:
            if (!reader.documentVersion().isEmpty()) {
                writer.writeStartDocument(reader.documentVersion().toString(),
                                          reader.isStandaloneDocument());
            }
            break;
        case QXmlStreamReader::EndDocument:
            writer.writeEndDocument();
            break;
        case QXmlStreamReader::StartElement: {
            ++depth;
            if (depth > kMaxStructuredDepth) {
                if (warningOut) *warningOut = text("XML 嵌套层级过深，已回退为原始文本");
                return false;
            }
            writer.writeStartElement(reader.qualifiedName().toString());
            const QXmlStreamNamespaceDeclarations ns = reader.namespaceDeclarations();
            QVector<QPair<QString, QString>> sortedNs;
            sortedNs.reserve(ns.size());
            for (const QXmlStreamNamespaceDeclaration& decl : ns) {
                sortedNs.append({decl.prefix().toString(), decl.namespaceUri().toString()});
            }
            std::sort(sortedNs.begin(), sortedNs.end());
            for (const auto& pair : sortedNs) {
                if (pair.first.isEmpty()) {
                    writer.writeDefaultNamespace(pair.second);
                } else {
                    writer.writeNamespace(pair.second, pair.first);
                }
            }
            const QXmlStreamAttributes attrs = reader.attributes();
            QVector<QPair<QString, QString>> sortedAttrs;
            sortedAttrs.reserve(attrs.size());
            for (const QXmlStreamAttribute& attr : attrs) {
                sortedAttrs.append({attr.qualifiedName().toString(), attr.value().toString()});
            }
            std::sort(sortedAttrs.begin(), sortedAttrs.end());
            for (const auto& pair : sortedAttrs) {
                writer.writeAttribute(pair.first, pair.second);
            }
            break;
        }
        case QXmlStreamReader::EndElement:
            if (depth > 0) --depth;
            writer.writeEndElement();
            break;
        case QXmlStreamReader::Characters:
            if (reader.isCDATA()) {
                writer.writeCDATA(reader.text().toString());
            } else if (!reader.isWhitespace()) {
                writer.writeCharacters(reader.text().toString().trimmed());
            }
            break;
        case QXmlStreamReader::Comment:
            writer.writeComment(reader.text().toString().trimmed());
            break;
        case QXmlStreamReader::ProcessingInstruction:
            writer.writeProcessingInstruction(reader.processingInstructionTarget().toString(),
                                              reader.processingInstructionData().toString());
            break;
        case QXmlStreamReader::DTD:
            writer.writeDTD(reader.text().toString());
            break;
        default:
            break;
        }
    }
    if (reader.hasError()) {
        if (warningOut) {
            *warningOut = text("XML 解析失败（第 %1 行第 %2 列），已回退为原始文本")
                              .arg(reader.lineNumber())
                              .arg(reader.columnNumber());
        }
        return false;
    }
    if (!out.endsWith(QLatin1Char('\n'))) out.append(QLatin1Char('\n'));
    *formattedOut = out;
    return true;
}

bool canonicalizeIni(const QString& input, QString* formattedOut, QString* warningOut)
{
    Q_UNUSED(warningOut);
    struct IniSection {
        QString name;
        QVector<QPair<QString, QString>> entries;
    };
    QVector<IniSection> sections;
    QHash<QString, int> sectionIndex;
    auto ensureSection = [&](const QString& name) -> int {
        const QString key = name.toLower();
        auto it = sectionIndex.constFind(key);
        if (it != sectionIndex.constEnd()) return it.value();
        const int idx = sections.size();
        sections.append(IniSection{name, {}});
        sectionIndex.insert(key, idx);
        return idx;
    };
    int currentIdx = ensureSection(QString());
    const QStringList lines = input.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char(';')) || trimmed.startsWith(QLatin1Char('#'))) {
            continue;
        }
        if (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']')) && trimmed.size() >= 2) {
            const QString secName = trimmed.mid(1, trimmed.size() - 2).trimmed();
            currentIdx = ensureSection(secName);
            continue;
        }
        const int eqPos = trimmed.indexOf(QLatin1Char('='));
        if (eqPos > 0) {
            const QString k = trimmed.left(eqPos).trimmed();
            const QString v = trimmed.mid(eqPos + 1).trimmed();
            sections[currentIdx].entries.append({k, v});
        } else {
            sections[currentIdx].entries.append({trimmed, QString()});
        }
    }
    std::stable_sort(sections.begin(), sections.end(), [](const IniSection& a, const IniSection& b) {
        if (a.name.isEmpty() != b.name.isEmpty()) return a.name.isEmpty();
        const int cmp = QString::compare(a.name, b.name, Qt::CaseInsensitive);
        return cmp != 0 ? (cmp < 0) : (a.name < b.name);
    });
    QString out;
    out.reserve(input.size() + 64);
    bool firstBlock = true;
    for (IniSection& sec : sections) {
        if (sec.name.isEmpty() && sec.entries.isEmpty()) continue;
        std::stable_sort(sec.entries.begin(), sec.entries.end(),
                         [](const QPair<QString, QString>& a, const QPair<QString, QString>& b) {
                             const int cmp = QString::compare(a.first, b.first, Qt::CaseInsensitive);
                             return cmp != 0 ? (cmp < 0) : (a.first < b.first);
                         });
        if (!firstBlock) out.append(QLatin1Char('\n'));
        firstBlock = false;
        if (!sec.name.isEmpty()) {
            out.append(QLatin1Char('['));
            out.append(sec.name);
            out.append(QLatin1String("]\n"));
        }
        for (const auto& entry : sec.entries) {
            if (entry.second.isEmpty() && !entry.first.contains(QLatin1Char('='))) {
                out.append(entry.first);
                out.append(QLatin1Char('\n'));
            } else {
                out.append(entry.first);
                out.append(QLatin1String(" = "));
                out.append(entry.second);
                out.append(QLatin1Char('\n'));
            }
        }
    }
    *formattedOut = out;
    return true;
}

} // namespace

bool preprocessStructuredText(const QString& input,
                              StructuredFormat format,
                              QString* formattedOut,
                              QString* warningOut)
{
    if (!formattedOut) return false;
    if (format == StructuredFormat::None || format == StructuredFormat::Auto) {
        *formattedOut = input;
        return true;
    }
    if (input.size() > kMaxStructuredInputChars) {
        if (warningOut) *warningOut = text("文件超过 16 MiB，已回退为原始文本比较");
        return false;
    }
    switch (format) {
    case StructuredFormat::Json:
        return canonicalizeJson(input, formattedOut, warningOut);
    case StructuredFormat::Xml:
        return canonicalizeXml(input, formattedOut, warningOut);
    case StructuredFormat::Ini:
        return canonicalizeIni(input, formattedOut, warningOut);
    default:
        *formattedOut = input;
        return true;
    }
}

bool isDocumentTextPath(const QString& path)
{
    const QString lower = path.toLower();
    if (lower.endsWith(QLatin1String(".docx")) || lower.endsWith(QLatin1String(".pdf"))) {
        return true;
    }
    return externalconverter::hasConverterForPath(path);
}

bool extractDocumentText(const QString& path, QString* textOut, QString* error)
{
    if (!textOut) {
        if (error) *error = text("文档纯文本输出目标为空。");
        return false;
    }
    textOut->clear();
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        if (error) *error = text("文档文件不存在：") + path;
        return false;
    }
    if (externalconverter::hasConverterForPath(path)) {
        return externalconverter::convertToText(path, textOut, error);
    }
    const QString lower = path.toLower();
    if (lower.endsWith(QLatin1String(".docx"))) {
        return docext::extractDocxText(path, textOut, error);
    }
    if (lower.endsWith(QLatin1String(".pdf"))) {
        return docext::extractPdfText(path, textOut, error);
    }
    if (error) *error = text("不支持的文档提取格式：") + path;
    return false;
}

} // namespace textcompare
