#include "textcomparer_internal.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QPair>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <QtZlib/zlib.h>
#include <private/qzipreader_p.h>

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
constexpr qint64 kMaxDocFileBytes = 32ll * 1024ll * 1024ll;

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

bool formatJsonValue(const QJsonValue& val, int indent, int depth, QString* out, QString* warningOut)
{
    if (depth > kMaxStructuredDepth) {
        if (warningOut) *warningOut = text("JSON 嵌套层级过深，已回退为原始文本");
        return false;
    }
    if (out->size() > kMaxStructuredOutputChars) {
        if (warningOut) *warningOut = text("JSON 展开体积超过上限，已回退为原始文本");
        return false;
    }
    if (val.isObject()) {
        const QJsonObject obj = val.toObject();
        if (obj.isEmpty()) {
            out->append(QLatin1String("{}"));
            return true;
        }
        QStringList keys = obj.keys();
        std::sort(keys.begin(), keys.end());
        out->append(QLatin1String("{\n"));
        const QString childPad(indent + 2, QLatin1Char(' '));
        for (int i = 0; i < keys.size(); ++i) {
            out->append(childPad);
            out->append(jsonEscapeString(keys.at(i)));
            out->append(QLatin1String(": "));
            if (!formatJsonValue(obj.value(keys.at(i)), indent + 2, depth + 1, out, warningOut)) {
                return false;
            }
            if (i + 1 < keys.size()) out->append(QLatin1Char(','));
            out->append(QLatin1Char('\n'));
        }
        out->append(QString(indent, QLatin1Char(' ')));
        out->append(QLatin1Char('}'));
        return true;
    }
    if (val.isArray()) {
        const QJsonArray arr = val.toArray();
        if (arr.isEmpty()) {
            out->append(QLatin1String("[]"));
            return true;
        }
        out->append(QLatin1String("[\n"));
        const QString childPad(indent + 2, QLatin1Char(' '));
        for (int i = 0; i < arr.size(); ++i) {
            out->append(childPad);
            if (!formatJsonValue(arr.at(i), indent + 2, depth + 1, out, warningOut)) {
                return false;
            }
            if (i + 1 < arr.size()) out->append(QLatin1Char(','));
            out->append(QLatin1Char('\n'));
        }
        out->append(QString(indent, QLatin1Char(' ')));
        out->append(QLatin1Char(']'));
        return true;
    }
    if (val.isString()) {
        out->append(jsonEscapeString(val.toString()));
    } else if (val.isBool()) {
        out->append(val.toBool() ? QLatin1String("true") : QLatin1String("false"));
    } else if (val.isNull() || val.isUndefined()) {
        out->append(QLatin1String("null"));
    } else if (val.isDouble()) {
        const double d = val.toDouble();
        const qint64 iv = static_cast<qint64>(d);
        if (static_cast<double>(iv) == d && d > -9007199254740992.0 && d < 9007199254740992.0) {
            out->append(QString::number(iv));
        } else {
            out->append(QString::number(d, 'g', 15));
        }
    }
    return true;
}

bool canonicalizeJson(const QString& input, QString* formattedOut, QString* warningOut)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(input.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || doc.isNull()) {
        if (warningOut) {
            *warningOut = text("JSON 解析失败（偏移 %1），已回退为原始文本").arg(parseError.offset);
        }
        return false;
    }
    QString out;
    out.reserve(input.size() + 256);
    const QJsonValue root = doc.isObject() ? QJsonValue(doc.object())
                                           : QJsonValue(doc.array());
    if (!formatJsonValue(root, 0, 0, &out, warningOut)) return false;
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

bool extractDocxText(const QString& path, QString* textOut, QString* error)
{
    QZipReader zip(path, QIODevice::ReadOnly);
    if (!zip.exists() || zip.status() != QZipReader::NoError) {
        if (error) *error = text("无法打开 DOCX 文档（不是有效的 ZIP/OOXML 包）：") + path;
        return false;
    }
    const QByteArray xmlBytes = zip.fileData(QStringLiteral("word/document.xml"));
    if (xmlBytes.isEmpty()) {
        if (error) *error = text("DOCX 文档缺少 word/document.xml 正文内容：");
        return false;
    }
    if (xmlBytes.size() > kMaxDocFileBytes) {
        if (error) *error = text("DOCX 正文 XML 超过 32 MiB 安全上限。");
        return false;
    }
    QXmlStreamReader xml(xmlBytes);
    QString out;
    out.reserve(xmlBytes.size() / 3);
    bool inParagraph = false;
    bool paraHasText = false;
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            const QStringView name = xml.name();
            if (name == u"p") {
                inParagraph = true;
                paraHasText = false;
            } else if (name == u"t") {
                const QString chunk = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                out.append(chunk);
                if (!chunk.isEmpty()) paraHasText = true;
            } else if (name == u"tab") {
                out.append(QLatin1Char('\t'));
                paraHasText = true;
            } else if (name == u"br" || name == u"cr") {
                out.append(QLatin1Char('\n'));
            }
        } else if (token == QXmlStreamReader::EndElement) {
            if (xml.name() == u"p" && inParagraph) {
                if (paraHasText || !out.endsWith(QLatin1Char('\n'))) {
                    out.append(QLatin1Char('\n'));
                }
                inParagraph = false;
            }
        }
    }
    if (xml.hasError()) {
        if (error) *error = text("解析 DOCX 正文 XML 失败：") + xml.errorString();
        return false;
    }
    *textOut = out;
    return true;
}

QByteArray inflatePdfStream(const QByteArray& compressed)
{
    z_stream strm;
    std::memset(&strm, 0, sizeof(strm));
    if (inflateInit(&strm) != Z_OK) {
        return QByteArray();
    }
    strm.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(compressed.constData()));
    strm.avail_in = static_cast<uInt>(compressed.size());
    QByteArray out;
    QByteArray chunk(65536, Qt::Uninitialized);
    int ret = Z_OK;
    while (ret == Z_OK) {
        strm.next_out = reinterpret_cast<Bytef*>(chunk.data());
        strm.avail_out = static_cast<uInt>(chunk.size());
        ret = inflate(&strm, Z_NO_FLUSH);
        const int produced = chunk.size() - static_cast<int>(strm.avail_out);
        if (produced > 0) {
            if (out.size() + produced > kMaxDocFileBytes) {
                inflateEnd(&strm);
                return QByteArray();
            }
            out.append(chunk.constData(), produced);
        }
        if (ret == Z_STREAM_END) break;
        if (ret != Z_OK) {
            inflateEnd(&strm);
            return QByteArray();
        }
    }
    inflateEnd(&strm);
    return out;
}

QString decodePdfStringBytes(const QByteArray& raw)
{
    if (raw.size() >= 2
        && static_cast<unsigned char>(raw.at(0)) == 0xFE
        && static_cast<unsigned char>(raw.at(1)) == 0xFF) {
        QString out;
        for (int i = 2; i + 1 < raw.size(); i += 2) {
            const ushort code = (static_cast<unsigned char>(raw.at(i)) << 8)
                | static_cast<unsigned char>(raw.at(i + 1));
            out.append(QChar(code));
        }
        return out;
    }
    return QString::fromLatin1(raw);
}

void extractPdfTextOps(const QByteArray& content, QString* out)
{
    const int n = content.size();
    int i = 0;
    bool inText = false;
    QString currentLine;
    auto flushLine = [&]() {
        if (!currentLine.isEmpty()) {
            out->append(currentLine);
            out->append(QLatin1Char('\n'));
            currentLine.clear();
        }
    };
    while (i < n) {
        const char ch = content.at(i);
        if (!inText) {
            if (ch == 'B' && i + 1 < n && content.at(i + 1) == 'T'
                && (i == 0 || std::isspace(static_cast<unsigned char>(content.at(i - 1))))
                && (i + 2 >= n || std::isspace(static_cast<unsigned char>(content.at(i + 2))))) {
                inText = true;
                i += 2;
                continue;
            }
            ++i;
            continue;
        }
        if (ch == 'E' && i + 1 < n && content.at(i + 1) == 'T'
            && (i == 0 || std::isspace(static_cast<unsigned char>(content.at(i - 1))))
            && (i + 2 >= n || std::isspace(static_cast<unsigned char>(content.at(i + 2))))) {
            flushLine();
            inText = false;
            i += 2;
            continue;
        }
        if (ch == '(') {
            ++i;
            QByteArray raw;
            int depth = 1;
            while (i < n && depth > 0) {
                const char c = content.at(i++);
                if (c == '\\' && i < n) {
                    const char esc = content.at(i++);
                    switch (esc) {
                    case 'n': raw.append('\n'); break;
                    case 'r': raw.append('\r'); break;
                    case 't': raw.append('\t'); break;
                    case 'b': raw.append('\b'); break;
                    case 'f': raw.append('\f'); break;
                    case '(': case ')': case '\\': raw.append(esc); break;
                    default:
                        if (esc >= '0' && esc <= '7') {
                            int val = esc - '0';
                            for (int d = 0; d < 2 && i < n && content.at(i) >= '0' && content.at(i) <= '7'; ++d) {
                                val = val * 8 + (content.at(i++) - '0');
                            }
                            raw.append(static_cast<char>(val & 0xff));
                        } else {
                            raw.append(esc);
                        }
                        break;
                    }
                } else if (c == '(') {
                    ++depth;
                    raw.append(c);
                } else if (c == ')') {
                    --depth;
                    if (depth > 0) raw.append(c);
                } else {
                    raw.append(c);
                }
            }
            currentLine.append(decodePdfStringBytes(raw));
            continue;
        }
        if (ch == '<' && (i + 1 >= n || content.at(i + 1) != '<')) {
            ++i;
            QByteArray hex;
            while (i < n && content.at(i) != '>') {
                if (!std::isspace(static_cast<unsigned char>(content.at(i)))) {
                    hex.append(content.at(i));
                }
                ++i;
            }
            if (i < n) ++i;
            if (hex.size() % 2 == 1) hex.append('0');
            currentLine.append(decodePdfStringBytes(QByteArray::fromHex(hex)));
            continue;
        }
        if (ch == 'T' && i + 1 < n) {
            const char c2 = content.at(i + 1);
            if (c2 == '*' || c2 == 'd' || c2 == 'D') {
                flushLine();
                i += 2;
                continue;
            }
        }
        ++i;
    }
    flushLine();
}

bool extractPdfText(const QString& path, QString* textOut, QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法打开 PDF 文件：") + path;
        return false;
    }
    if (file.size() > kMaxDocFileBytes) {
        if (error) *error = text("PDF 文件超过 32 MiB 纯文本提取安全上限。");
        return false;
    }
    const QByteArray bytes = file.readAll();
    if (!bytes.startsWith("%PDF-")) {
        if (error) *error = text("不是有效的 PDF 文件头：") + path;
        return false;
    }
    QString out;
    int pos = 0;
    while (pos < bytes.size()) {
        const int sIdx = bytes.indexOf("stream", pos);
        if (sIdx < 0) break;
        int dataStart = sIdx + 6;
        if (dataStart < bytes.size() && bytes.at(dataStart) == '\r') ++dataStart;
        if (dataStart < bytes.size() && bytes.at(dataStart) == '\n') ++dataStart;
        const int eIdx = bytes.indexOf("endstream", dataStart);
        if (eIdx < 0) break;
        const QByteArray dictHeader = bytes.mid(qMax(0, sIdx - 512), qMin(sIdx, 512));
        QByteArray streamData = bytes.mid(dataStart, eIdx - dataStart);
        while (!streamData.isEmpty() && (streamData.endsWith('\n') || streamData.endsWith('\r'))) {
            streamData.chop(1);
        }
        if (dictHeader.contains("/FlateDecode")) {
            const QByteArray inflated = inflatePdfStream(streamData);
            if (!inflated.isEmpty()) {
                extractPdfTextOps(inflated, &out);
            }
        } else {
            extractPdfTextOps(streamData, &out);
        }
        pos = eIdx + 9;
    }
    if (out.isEmpty()) {
        // Fallback for uncompressed inline BT..ET outside streams
        extractPdfTextOps(bytes, &out);
    }
    *textOut = out;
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
    return lower.endsWith(QLatin1String(".docx")) || lower.endsWith(QLatin1String(".pdf"));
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
    const QString lower = path.toLower();
    if (lower.endsWith(QLatin1String(".docx"))) {
        return extractDocxText(path, textOut, error);
    }
    if (lower.endsWith(QLatin1String(".pdf"))) {
        return extractPdfText(path, textOut, error);
    }
    if (error) *error = text("不支持的文档提取格式：") + path;
    return false;
}

} // namespace textcompare
