#include "document_extractor.h"
#include "textcodec.h"

#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QStringList>
#include <QVector>
#include <QXmlStreamReader>
#include <QtZlib/zlib.h>
#include <private/qzipreader_p.h>

#include <cctype>
#include <cstring>

namespace textcompare {
namespace docext {
namespace {

constexpr qint64 kMaxDocFileBytes = 32ll * 1024ll * 1024ll;
constexpr int kMaxExtractedChars = 32 * 1024 * 1024;

QString text(const char* value) { return QString::fromUtf8(value); }

bool extractWordXml(const QByteArray& xmlBytes, QString* out, QString* error)
{
    if (xmlBytes.size() > kMaxDocFileBytes) {
        if (error) *error = text("DOCX 正文 XML 超过 32 MiB 安全上限。");
        return false;
    }
    QXmlStreamReader xml(xmlBytes);
    int paragraphDepth = 0;
    int tableRowDepth = 0;
    int tableCellDepth = 0;
    bool cellHasContent = false;
    bool rowHasCell = false;
    bool paraHasText = false;

    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (out->size() > kMaxExtractedChars) break;
        if (token == QXmlStreamReader::StartElement) {
            const QStringView name = xml.name();
            if (name == u"Fallback" || name == u"del" || name == u"delText"
                || name == u"instrText" || name == u"fldChar" || name == u"pPr"
                || name == u"rPr" || name == u"tblPr" || name == u"tblGrid") {
                xml.skipCurrentElement();
                continue;
            }
            if (name == u"tr") {
                ++tableRowDepth;
                rowHasCell = false;
            } else if (name == u"tc") {
                if (tableRowDepth > 0 && rowHasCell && tableCellDepth == 0) {
                    out->append(QStringLiteral(" | "));
                }
                ++tableCellDepth;
                rowHasCell = true;
                cellHasContent = false;
            } else if (name == u"p") {
                if (tableCellDepth > 0 && cellHasContent) {
                    out->append(QLatin1Char(' '));
                }
                ++paragraphDepth;
                paraHasText = false;
            } else if (name == u"t") {
                const QString chunk = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                if (!chunk.isEmpty()) {
                    out->append(chunk);
                    paraHasText = true;
                    if (tableCellDepth > 0) cellHasContent = true;
                }
            } else if (name == u"tab") {
                out->append(QLatin1Char('\t'));
                paraHasText = true;
                if (tableCellDepth > 0) cellHasContent = true;
            } else if (name == u"br" || name == u"cr") {
                out->append(tableCellDepth > 0 ? QLatin1Char(' ') : QLatin1Char('\n'));
            }
        } else if (token == QXmlStreamReader::EndElement) {
            const QStringView name = xml.name();
            if (name == u"p" && paragraphDepth > 0) {
                --paragraphDepth;
                if (tableCellDepth == 0 && paragraphDepth == 0) {
                    if (paraHasText || !out->endsWith(QLatin1Char('\n'))) {
                        out->append(QLatin1Char('\n'));
                    }
                }
            } else if (name == u"tc" && tableCellDepth > 0) {
                --tableCellDepth;
            } else if (name == u"tr" && tableRowDepth > 0) {
                --tableRowDepth;
                if (tableRowDepth == 0 && !out->endsWith(QLatin1Char('\n'))) {
                    out->append(QLatin1Char('\n'));
                }
            }
        }
    }
    if (xml.hasError()) {
        if (error) *error = text("解析 DOCX 正文 XML 失败：") + xml.errorString();
        return false;
    }
    return true;
}

QByteArray inflatePdfStream(const QByteArray& compressed)
{
    if (compressed.isEmpty()) return QByteArray();
    z_stream strm;
    std::memset(&strm, 0, sizeof(strm));
    if (inflateInit(&strm) != Z_OK) return QByteArray();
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

QString utf16BeHexToString(const QByteArray& hexBytes)
{
    QByteArray clean;
    clean.reserve(hexBytes.size());
    for (char c : hexBytes) if (std::isxdigit(static_cast<unsigned char>(c))) clean.append(c);
    if (clean.isEmpty()) return QString();
    if (clean.size() % 2 == 1) clean.prepend('0');
    const QByteArray raw = QByteArray::fromHex(clean);
    if (raw.size() == 1) return QString(QChar(static_cast<unsigned char>(raw.at(0))));
    QString out;
    for (int i = 0; i + 1 < raw.size(); i += 2) {
        const ushort u = static_cast<ushort>((static_cast<unsigned char>(raw.at(i)) << 8)
                                             | static_cast<unsigned char>(raw.at(i + 1)));
        if (u != 0) out.append(QChar(u));
    }
    return out;
}

struct PdfCMap {
    QHash<quint32, QString> map1;
    QHash<quint32, QString> map2;
    bool has2Byte = false;
    bool has1Byte = false;
    bool isEmpty() const { return map1.isEmpty() && map2.isEmpty(); }
};

void mergeCMapInto(const PdfCMap& src, PdfCMap* dst)
{
    for (auto it = src.map1.constBegin(); it != src.map1.constEnd(); ++it)
        if (!dst->map1.contains(it.key())) dst->map1.insert(it.key(), it.value());
    for (auto it = src.map2.constBegin(); it != src.map2.constEnd(); ++it)
        if (!dst->map2.contains(it.key())) dst->map2.insert(it.key(), it.value());
    dst->has1Byte = dst->has1Byte || src.has1Byte;
    dst->has2Byte = dst->has2Byte || src.has2Byte;
}

bool readHexToken(const QByteArray& data, int* pos, QByteArray* hexOut)
{
    const int n = data.size();
    while (*pos < n && data.at(*pos) != '<') ++(*pos);
    if (*pos >= n) return false;
    const int start = ++(*pos);
    while (*pos < n && data.at(*pos) != '>') ++(*pos);
    if (*pos >= n) return false;
    *hexOut = data.mid(start, *pos - start).trimmed();
    ++(*pos);
    return true;
}

quint32 parseHexCode(const QByteArray& hex, int* byteLenOut)
{
    QByteArray clean;
    for (char c : hex) if (std::isxdigit(static_cast<unsigned char>(c))) clean.append(c);
    if (byteLenOut) *byteLenOut = (clean.size() + 1) / 2;
    bool ok = false;
    return clean.toUInt(&ok, 16);
}

void parseCMapStream(const QByteArray& cmapData, PdfCMap* out)
{
    // Parse beginbfchar ... endbfchar
    int pos = 0;
    while ((pos = cmapData.indexOf("beginbfchar", pos)) >= 0) {
        pos += 11;
        const int end = cmapData.indexOf("endbfchar", pos);
        if (end < 0) break;
        int cur = pos;
        while (cur < end) {
            QByteArray srcHex, dstHex;
            if (!readHexToken(cmapData, &cur, &srcHex) || cur > end) break;
            if (!readHexToken(cmapData, &cur, &dstHex) || cur > end) break;
            int byteLen = 0;
            const quint32 code = parseHexCode(srcHex, &byteLen);
            const QString uni = utf16BeHexToString(dstHex);
            if (!uni.isEmpty()) {
                if (byteLen >= 2) {
                    out->map2.insert(code, uni);
                    out->has2Byte = true;
                } else {
                    out->map1.insert(code, uni);
                    out->has1Byte = true;
                }
            }
        }
        pos = end + 9;
    }

    // Parse beginbfrange ... endbfrange
    pos = 0;
    while ((pos = cmapData.indexOf("beginbfrange", pos)) >= 0) {
        pos += 12;
        const int end = cmapData.indexOf("endbfrange", pos);
        if (end < 0) break;
        int cur = pos;
        while (cur < end) {
            QByteArray loHex, hiHex;
            if (!readHexToken(cmapData, &cur, &loHex) || cur > end) break;
            if (!readHexToken(cmapData, &cur, &hiHex) || cur > end) break;
            int loLen = 0, hiLen = 0;
            const quint32 lo = parseHexCode(loHex, &loLen);
            const quint32 hi = parseHexCode(hiHex, &hiLen);
            const bool twoByte = (loLen >= 2 || hiLen >= 2);
            while (cur < end && std::isspace(static_cast<unsigned char>(cmapData.at(cur)))) ++cur;
            if (cur >= end) break;
            const quint32 span = (hi >= lo) ? qMin<quint32>(hi - lo, 65535u) : 0u;
            if (cmapData.at(cur) == '[') {
                ++cur;
                const int arrEnd = cmapData.indexOf(']', cur);
                if (arrEnd < 0 || arrEnd > end) break;
                for (quint32 offset = 0; offset <= span && cur < arrEnd; ++offset) {
                    QByteArray itemHex;
                    if (!readHexToken(cmapData, &cur, &itemHex) || cur > arrEnd) break;
                    const QString uni = utf16BeHexToString(itemHex);
                    if (!uni.isEmpty()) {
                        if (twoByte) { out->map2.insert(lo + offset, uni); out->has2Byte = true; }
                        else { out->map1.insert(lo + offset, uni); out->has1Byte = true; }
                    }
                }
                cur = arrEnd + 1;
            } else if (cmapData.at(cur) == '<') {
                QByteArray dstHex;
                if (!readHexToken(cmapData, &cur, &dstHex) || cur > end) break;
                const QString baseUni = utf16BeHexToString(dstHex);
                if (!baseUni.isEmpty()) {
                    const ushort lastUnit = baseUni.at(baseUni.size() - 1).unicode();
                    const QString prefix = baseUni.left(baseUni.size() - 1);
                    for (quint32 offset = 0; offset <= span; ++offset) {
                        const quint32 nextUnit = static_cast<quint32>(lastUnit) + offset;
                        if (nextUnit > 0xFFFFu) break;
                        const QString mapped = prefix + QChar(static_cast<ushort>(nextUnit));
                        if (twoByte) { out->map2.insert(lo + offset, mapped); out->has2Byte = true; }
                        else { out->map1.insert(lo + offset, mapped); out->has1Byte = true; }
                    }
                }
            }
        }
        pos = end + 10;
    }
}

enum class PdfFontEncoding { Default, UniGbUcs2, GbkEuc };
struct PdfFontInfo { int toUnicodeObj = -1; PdfFontEncoding encoding = PdfFontEncoding::Default; };
struct PdfStreamItem { int objId = -1; QByteArray dict; QByteArray data; bool flate = false; };

qint64 parseDirectLength(const QByteArray& dict)
{
    static const QRegularExpression re(QStringLiteral("/Length\\s+(\\d+)(?!\\s+\\d+\\s+R)"));
    const auto m = re.match(QString::fromLatin1(dict));
    if (!m.hasMatch()) return -1;
    bool ok = false;
    const qint64 v = m.captured(1).toLongLong(&ok);
    return (ok && v >= 0 && v <= kMaxDocFileBytes) ? v : -1;
}

bool isPdfDelimiter(unsigned char c)
{
    return std::isspace(c) || c == '(' || c == ')' || c == '<' || c == '>'
        || c == '[' || c == ']' || c == '{' || c == '}' || c == '/' || c == '%';
}

QString decodeWithCMap(const QByteArray& raw, const PdfCMap& cmap, int* mappedOut)
{
    QString out;
    int mapped = 0;
    const int n = raw.size();
    int i = 0;
    while (i < n) {
        if (cmap.has2Byte && i + 1 < n) {
            const quint32 c2 = (static_cast<quint32>(static_cast<unsigned char>(raw.at(i))) << 8)
                | static_cast<quint32>(static_cast<unsigned char>(raw.at(i + 1)));
            const auto it2 = cmap.map2.constFind(c2);
            if (it2 != cmap.map2.constEnd()) {
                out.append(it2.value());
                ++mapped;
                i += 2;
                continue;
            }
        }
        const quint32 c1 = static_cast<unsigned char>(raw.at(i));
        const auto it1 = cmap.map1.constFind(c1);
        if (it1 != cmap.map1.constEnd()) {
            out.append(it1.value());
            ++mapped;
            ++i;
            continue;
        }
        if (cmap.has2Byte && !cmap.has1Byte && i + 1 < n) {
            i += 2;
        } else {
            if (c1 >= 0x20u && c1 <= 0x7Eu) out.append(QChar(c1));
            ++i;
        }
    }
    if (mappedOut) *mappedOut = mapped;
    return out;
}

QString decodePdfString(const QByteArray& raw,
                        const PdfCMap* activeCMap,
                        PdfFontEncoding fontEnc,
                        const PdfCMap& fallbackCMap)
{
    if (raw.isEmpty()) return QString();
    if (raw.size() >= 2
        && static_cast<unsigned char>(raw.at(0)) == 0xFEu
        && static_cast<unsigned char>(raw.at(1)) == 0xFFu) {
        QString out;
        for (int i = 2; i + 1 < raw.size(); i += 2) {
            const ushort code = static_cast<ushort>(
                (static_cast<unsigned char>(raw.at(i)) << 8)
                | static_cast<unsigned char>(raw.at(i + 1)));
            out.append(QChar(code));
        }
        return out;
    }
    if (activeCMap && !activeCMap->isEmpty()) {
        int mapped = 0;
        const QString s = decodeWithCMap(raw, *activeCMap, &mapped);
        if (mapped > 0) return s;
    }
    if (fontEnc == PdfFontEncoding::UniGbUcs2 && (raw.size() % 2) == 0) {
        QString out;
        for (int i = 0; i + 1 < raw.size(); i += 2) {
            const ushort code = static_cast<ushort>(
                (static_cast<unsigned char>(raw.at(i)) << 8)
                | static_cast<unsigned char>(raw.at(i + 1)));
            if (code >= 0x20u) out.append(QChar(code));
        }
        if (!out.isEmpty()) return out;
    }
    if (fontEnc == PdfFontEncoding::GbkEuc) {
        return textcodec::decodeLine(raw, textcodec::Encoding::Gb18030);
    }
    if (!fallbackCMap.isEmpty()) {
        bool hasNonPrintableOrHigh = false;
        for (char c : raw) {
            const unsigned char u = static_cast<unsigned char>(c);
            if (u < 0x20u || u >= 0x80u) { hasNonPrintableOrHigh = true; break; }
        }
        if (hasNonPrintableOrHigh || (fallbackCMap.has2Byte && (raw.size() % 2) == 0)) {
            int mapped = 0;
            const QString s = decodeWithCMap(raw, fallbackCMap, &mapped);
            const int expected = fallbackCMap.has2Byte ? qMax(1, raw.size() / 2) : raw.size();
            if (mapped * 2 >= expected) return s;
        }
    }
    // Clean WinAnsi/Windows-1252 printable fallback
    const QString decoded = textcodec::decodeLine(raw, textcodec::Encoding::Windows1252);
    QString clean;
    clean.reserve(decoded.size());
    for (QChar ch : decoded) {
        if (ch == QLatin1Char('\t') || ch == QLatin1Char('\n') || ch.unicode() >= 0x20u) {
            clean.append(ch);
        }
    }
    return clean;
}

void extractPdfTextOps(const QByteArray& content,
                       const QHash<QByteArray, int>& fontNameToObj,
                       const QHash<int, PdfFontInfo>& fontObjs,
                       const QHash<int, PdfCMap>& cmapsByObj,
                       const PdfCMap& fallbackCMap,
                       QString* out)
{
    const int n = content.size();
    int i = 0;
    bool inText = false;
    QString currentLine;
    QByteArray lastName;
    const PdfCMap* activeCMap = nullptr;
    PdfFontEncoding activeEnc = PdfFontEncoding::Default;
    QVector<QByteArray> pendingStrings;

    auto flushLine = [&]() {
        if (!currentLine.trimmed().isEmpty()) {
            out->append(currentLine);
            out->append(QLatin1Char('\n'));
        }
        currentLine.clear();
    };
    auto emitPending = [&]() {
        for (const QByteArray& s : pendingStrings) {
            currentLine.append(decodePdfString(s, activeCMap, activeEnc, fallbackCMap));
        }
        pendingStrings.clear();
    };
    auto selectFont = [&](const QByteArray& fname) {
        activeCMap = nullptr;
        activeEnc = PdfFontEncoding::Default;
        const int fObj = fontNameToObj.value(fname, -1);
        if (fObj >= 0 && fontObjs.contains(fObj)) {
            const PdfFontInfo info = fontObjs.value(fObj);
            activeEnc = info.encoding;
            if (info.toUnicodeObj >= 0) {
                const auto it = cmapsByObj.constFind(info.toUnicodeObj);
                if (it != cmapsByObj.constEnd()) activeCMap = &it.value();
            }
        }
    };

    while (i < n && out->size() < kMaxExtractedChars) {
        const unsigned char ch = static_cast<unsigned char>(content.at(i));
        if (std::isspace(ch)) { ++i; continue; }
        if (ch == '%') {
            while (i < n && content.at(i) != '\n' && content.at(i) != '\r') ++i;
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
                    case '\r': if (i < n && content.at(i) == '\n') ++i; break;
                    case '\n': break;
                    case '(': case ')': case '\\': raw.append(esc); break;
                    default:
                        if (esc >= '0' && esc <= '7') {
                            int val = esc - '0';
                            for (int d = 0; d < 2 && i < n && content.at(i) >= '0' && content.at(i) <= '7'; ++d) {
                                val = val * 8 + (content.at(i++) - '0');
                            }
                            raw.append(static_cast<char>(val & 0xFF));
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
            if (inText) pendingStrings.append(raw);
            continue;
        }
        if (ch == '<' && i + 1 < n && content.at(i + 1) == '<') {
            i += 2;
            continue;
        }
        if (ch == '>' && i + 1 < n && content.at(i + 1) == '>') {
            i += 2;
            continue;
        }
        if (ch == '<') {
            ++i;
            QByteArray hex;
            while (i < n && content.at(i) != '>') {
                if (std::isxdigit(static_cast<unsigned char>(content.at(i)))) {
                    hex.append(content.at(i));
                }
                ++i;
            }
            if (i < n) ++i;
            if (hex.size() % 2 == 1) hex.append('0');
            if (inText) pendingStrings.append(QByteArray::fromHex(hex));
            continue;
        }
        if (ch == '/') {
            const int start = ++i;
            while (i < n && !isPdfDelimiter(static_cast<unsigned char>(content.at(i)))) ++i;
            lastName = content.mid(start, i - start);
            continue;
        }
        if (ch == '[' || ch == ']') {
            ++i;
            continue;
        }
        if (ch == '\'' || ch == '"') {
            if (inText) {
                flushLine();
                emitPending();
            }
            ++i;
            continue;
        }
        const int tokStart = i;
        while (i < n && !isPdfDelimiter(static_cast<unsigned char>(content.at(i)))) ++i;
        if (i == tokStart) { ++i; continue; }
        const QByteArray tok = content.mid(tokStart, i - tokStart);
        if (tok == "BT") {
            inText = true;
            pendingStrings.clear();
        } else if (tok == "ET") {
            flushLine();
            pendingStrings.clear();
            inText = false;
        } else if (inText) {
            if (tok == "Tf") {
                selectFont(lastName);
                pendingStrings.clear();
            } else if (tok == "Tj" || tok == "TJ") {
                emitPending();
            } else if (tok == "T*" || tok == "Td" || tok == "TD" || tok == "Tm") {
                flushLine();
                pendingStrings.clear();
            } else if (tok == "BDC" || tok == "BMC" || tok == "EMC") {
                pendingStrings.clear();
            }
        }
    }
    flushLine();
}

} // namespace

bool extractDocxText(const QString& path, QString* textOut, QString* error)
{
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile() || fi.size() > kMaxDocFileBytes) {
        if (error) *error = text("DOCX 文档不存在或超过 32 MiB 读取上限：") + path;
        return false;
    }
    QZipReader zip(path, QIODevice::ReadOnly);
    if (!zip.exists() || zip.status() != QZipReader::NoError) {
        if (error) *error = text("无法打开 DOCX 文档（不是有效的 ZIP/OOXML 包）：") + path;
        return false;
    }
    const auto readBoundedEntry = [&](const QString& entryName, bool* oversized) -> QByteArray {
        if (oversized) *oversized = false;
        for (const QZipReader::FileInfo& info : zip.fileInfoList()) {
            if (info.filePath == entryName) {
                if (info.size > kMaxDocFileBytes) { if (oversized) *oversized = true; return QByteArray(); }
                return zip.fileData(entryName);
            }
        }
        return QByteArray();
    };
    bool docOversized = false;
    const QByteArray xmlBytes = readBoundedEntry(QStringLiteral("word/document.xml"), &docOversized);
    if (docOversized) { if (error) *error = text("DOCX 正文解压体积超过 32 MiB 读取上限：") + path; return false; }
    if (xmlBytes.isEmpty()) { if (error) *error = text("DOCX 文档缺少 word/document.xml 正文内容：") + path; return false; }
    QString out;
    out.reserve(xmlBytes.size() / 3);
    if (!extractWordXml(xmlBytes, &out, error)) return false;
    bool fnOversized = false;
    const QByteArray footnotes = readBoundedEntry(QStringLiteral("word/footnotes.xml"), &fnOversized);
    if (!fnOversized && !footnotes.isEmpty()) {
        QString fnOut;
        if (extractWordXml(footnotes, &fnOut, nullptr) && !fnOut.trimmed().isEmpty()) {
            if (!out.endsWith(QLatin1Char('\n'))) out.append(QLatin1Char('\n'));
            out.append(fnOut);
        }
    }
    if (out.trimmed().isEmpty()) { if (error) *error = text("DOCX 文档未能提取到可比较的文本内容。"); return false; }
    *textOut = out;
    return true;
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

    // Detect encrypted PDFs early (do not silently return empty text and report equal!)
    static const QRegularExpression encryptRe(QStringLiteral("/Encrypt\\s+(\\d+\\s+\\d+\\s+R|<<)"));
    if (encryptRe.match(QString::fromLatin1(bytes.right(qMin(bytes.size(), 16384)))).hasMatch()
        || encryptRe.match(QString::fromLatin1(bytes.left(qMin(bytes.size(), 16384)))).hasMatch()) {
        if (error) *error = text("PDF 文档已加密，暂不支持提取文本对比。");
        return false;
    }

    // Pass 1: Collect indirect objects, font dicts, resource font maps, and streams
    QHash<int, PdfFontInfo> fontObjs;
    QHash<QByteArray, int> fontNameToObj;
    QVector<PdfStreamItem> streams;

    static const QRegularExpression objHeaderRe(QStringLiteral("(\\d+)\\s+\\d+\\s+obj\\b"));
    static const QRegularExpression toUniRe(QStringLiteral("/ToUnicode\\s+(\\d+)\\s+\\d+\\s+R"));
    static const QRegularExpression fontResRe(QStringLiteral("/([A-Za-z0-9_\\-\\.\\+]+)\\s+(\\d+)\\s+\\d+\\s+R"));

    int pos = 0;
    const int total = bytes.size();
    while (pos < total) {
        const int sIdx = bytes.indexOf("stream", pos);
        if (sIdx < 0) break;
        if (sIdx > 0 && !isPdfDelimiter(static_cast<unsigned char>(bytes.at(sIdx - 1)))) {
            pos = sIdx + 6;
            continue;
        }
        int dataStart = sIdx + 6;
        if (dataStart >= total) break;
        if (bytes.at(dataStart) == '\r' && dataStart + 1 < total && bytes.at(dataStart + 1) == '\n') {
            dataStart += 2;
        } else if (bytes.at(dataStart) == '\n') {
            ++dataStart;
        } else {
            pos = sIdx + 6;
            continue;
        }
        const int hdrStart = qMax(pos, sIdx - 1024);
        const QByteArray dictHeader = bytes.mid(hdrStart, sIdx - hdrStart);
        int objId = -1;
        auto objMatches = objHeaderRe.globalMatch(QString::fromLatin1(dictHeader));
        while (objMatches.hasNext()) {
            objId = objMatches.next().captured(1).toInt();
        }
        int eIdx = -1;
        const qint64 directLen = parseDirectLength(dictHeader);
        if (directLen >= 0 && directLen <= static_cast<qint64>(total - dataStart)) {
            const int endGuess = dataStart + static_cast<int>(directLen);
            const int probe = bytes.indexOf("endstream", endGuess);
            if (probe >= 0 && probe - endGuess <= 16) eIdx = endGuess;
        }
        if (eIdx < 0) {
            eIdx = bytes.indexOf("endstream", dataStart);
        }
        if (eIdx < 0) break;
        QByteArray rawStream = bytes.mid(dataStart, eIdx - dataStart);
        while (directLen < 0 && !rawStream.isEmpty()
               && (rawStream.endsWith('\n') || rawStream.endsWith('\r'))) {
            rawStream.chop(1);
        }
        PdfStreamItem item;
        item.objId = objId;
        item.dict = dictHeader;
        item.data = rawStream;
        item.flate = dictHeader.contains("/FlateDecode");
        streams.append(item);
        const int endPos = bytes.indexOf("endstream", eIdx);
        pos = (endPos >= 0) ? (endPos + 9) : (eIdx + 9);
    }

    // Scan font declarations & resource maps in non-stream metadata sections
    int scanPos = 0;
    while ((scanPos = bytes.indexOf(" obj", scanPos)) >= 0) {
        const int numStart = qMax(0, scanPos - 16);
        const QByteArray head = bytes.mid(numStart, scanPos - numStart + 4);
        const auto mObj = objHeaderRe.match(QString::fromLatin1(head));
        const int objId = mObj.hasMatch() ? mObj.captured(1).toInt() : -1;
        const int endObj = bytes.indexOf("endobj", scanPos + 4);
        const int nextStream = bytes.indexOf("stream", scanPos + 4);
        const int dictEnd = (nextStream >= 0 && (endObj < 0 || nextStream < endObj)) ? nextStream : endObj;
        if (dictEnd < 0) break;
        if (dictEnd - scanPos <= 8192) {
            const QByteArray chunk = bytes.mid(scanPos + 4, dictEnd - (scanPos + 4));
            const QString chunkStr = QString::fromLatin1(chunk);
            if (chunk.contains("/Type/Font") || chunk.contains("/Type /Font") || chunk.contains("/ToUnicode")) {
                PdfFontInfo info = fontObjs.value(objId);
                const auto mUni = toUniRe.match(chunkStr);
                if (mUni.hasMatch()) info.toUnicodeObj = mUni.captured(1).toInt();
                if (chunk.contains("/UniGB-UCS2") || chunk.contains("/UniGB-UTF16")) {
                    info.encoding = PdfFontEncoding::UniGbUcs2;
                } else if (chunk.contains("/GBK-EUC") || chunk.contains("/GB-EUC")) {
                    info.encoding = PdfFontEncoding::GbkEuc;
                }
                if (objId >= 0) fontObjs.insert(objId, info);
            }
            const int fontDictIdx = chunk.indexOf("/Font");
            if (fontDictIdx >= 0) {
                const QString sub = QString::fromLatin1(chunk.mid(fontDictIdx));
                auto fm = fontResRe.globalMatch(sub);
                while (fm.hasNext()) {
                    const auto hit = fm.next();
                    const QByteArray fname = hit.captured(1).toLatin1();
                    const int targetObj = hit.captured(2).toInt();
                    if (!fontNameToObj.contains(fname)) {
                        fontNameToObj.insert(fname, targetObj);
                    }
                }
            }
        }
        scanPos = (endObj >= 0 ? endObj + 6 : dictEnd + 6);
    }

    // Pass 2: Inflate & parse ToUnicode CMap streams first
    QHash<int, PdfCMap> cmapsByObj;
    PdfCMap fallbackCMap;
    QVector<int> cmapStreamIndices;
    for (int idx = 0; idx < streams.size(); ++idx) {
        const PdfStreamItem& item = streams.at(idx);
        if (item.dict.contains("/Subtype/Image") || item.dict.contains("/Subtype /Image")
            || item.dict.contains("/FontFile") || item.dict.contains("/Type/XRef")
            || item.dict.contains("/Type /XRef")) {
            continue;
        }
        const QByteArray payload = item.flate ? inflatePdfStream(item.data) : item.data;
        if (payload.isEmpty()) continue;
        if (payload.contains("begincmap") || payload.contains("beginbfchar")
            || payload.contains("beginbfrange")) {
            PdfCMap cmap;
            parseCMapStream(payload, &cmap);
            if (!cmap.isEmpty()) {
                if (item.objId >= 0) cmapsByObj.insert(item.objId, cmap);
                mergeCMapInto(cmap, &fallbackCMap);
                cmapStreamIndices.append(idx);
            }
        }
    }

    // Pass 3: Extract text from page / form content streams only (bounded decompression budget)
    constexpr qint64 kMaxTotalInflated = 96ll * 1024ll * 1024ll;
    qint64 totalInflated = 0;
    QString out;
    int cmapCursor = 0;
    for (int idx = 0; idx < streams.size() && out.size() < kMaxExtractedChars; ++idx) {
        if (cmapCursor < cmapStreamIndices.size() && cmapStreamIndices.at(cmapCursor) == idx) {
            ++cmapCursor;
            continue;
        }
        const PdfStreamItem& item = streams.at(idx);
        if (item.dict.contains("/Subtype/Image") || item.dict.contains("/Subtype /Image")
            || item.dict.contains("/FontFile") || item.dict.contains("/Metadata")
            || item.dict.contains("/Type/XRef") || item.dict.contains("/Type /XRef")
            || item.dict.contains("/Type/ObjStm") || item.dict.contains("/Type /ObjStm")
            || item.dict.contains("/EmbeddedFile") || item.dict.contains("/DCTDecode")
            || item.dict.contains("/JPXDecode") || item.dict.contains("/CCITTFaxDecode")) {
            continue;
        }
        if (totalInflated >= kMaxTotalInflated) break;
        const QByteArray payload = item.flate ? inflatePdfStream(item.data) : item.data;
        totalInflated += payload.size();
        if (payload.isEmpty() || !payload.contains("BT")) continue;
        extractPdfTextOps(payload, fontNameToObj, fontObjs, cmapsByObj, fallbackCMap, &out);
    }

    if (out.trimmed().isEmpty() && streams.isEmpty() && bytes.contains("BT")) {
        extractPdfTextOps(bytes, fontNameToObj, fontObjs, cmapsByObj, fallbackCMap, &out);
    }
    if (out.trimmed().isEmpty()) {
        if (error) *error = text("PDF 文档未能提取到可比较的文本（可能为纯扫描图像或受保护文档）。");
        return false;
    }
    *textOut = out;
    return true;
}

} // namespace docext
} // namespace textcompare
