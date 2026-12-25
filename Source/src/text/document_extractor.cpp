#include "archivecomparer.h"
#include "atomicdocumentwriter.h"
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

} // namespace

bool extractDocxText(const QString& path, QString* textOut, QString* error)
{
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile() || fi.size() > kMaxDocFileBytes) {
        if (error) *error = text("DOCX 文档不存在或超过 32 MiB 读取上限：") + path;
        return false;
    }
    QHash<QString, archivecompare::BoundedZipReadItem> entries;
    QString zipErr;
    if (!archivecompare::readBoundedZipEntries(
            path,
            {QStringLiteral("word/document.xml"), QStringLiteral("word/footnotes.xml")},
            static_cast<quint64>(kMaxDocFileBytes),
            &entries,
            &zipErr)) {
        if (error) *error = text("无法打开 DOCX 文档（不是有效的 ZIP/OOXML 包）：") + path;
        return false;
    }
    const archivecompare::BoundedZipReadItem docItem = entries.value(QStringLiteral("word/document.xml"));
    if (docItem.oversized) { if (error) *error = text("DOCX 正文解压体积超过 32 MiB 读取上限：") + path; return false; }
    if (docItem.data.isEmpty()) { if (error) *error = text("DOCX 文档缺少 word/document.xml 正文内容：") + path; return false; }
    QString out;
    out.reserve(docItem.data.size() / 3);
    if (!extractWordXml(docItem.data, &out, error)) return false;
    const archivecompare::BoundedZipReadItem fnItem = entries.value(QStringLiteral("word/footnotes.xml"));
    if (!fnItem.oversized && !fnItem.data.isEmpty()) {
        QString fnOut;
        if (extractWordXml(fnItem.data, &fnOut, nullptr) && !fnOut.trimmed().isEmpty()) {
            if (!out.endsWith(QLatin1Char('\n'))) out.append(QLatin1Char('\n'));
            out.append(fnOut);
        }
    }
    if (out.trimmed().isEmpty()) { if (error) *error = text("DOCX 文档未能提取到可比较的文本内容。"); return false; }
    *textOut = out;
    return true;
}

} // namespace docext
} // namespace textcompare
