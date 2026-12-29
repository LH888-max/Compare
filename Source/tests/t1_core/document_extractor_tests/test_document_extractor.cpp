#include "archivecomparer.h"
#include "archivewriter.h"
#include "document_extractor.h"
#include "textcomparer.h"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QtZlib/zlib.h>

#include <cstring>
#include <iostream>

namespace {

int g_failures = 0;

bool require(bool condition, const char* message)
{
    if (!condition) {
        ++g_failures;
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool writeRawFile(const QString& path, const QByteArray& data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

QByteArray zlibCompress(const QByteArray& plain)
{
    uLongf destLen = compressBound(static_cast<uLong>(plain.size()));
    QByteArray out(static_cast<int>(destLen), Qt::Uninitialized);
    if (compress(reinterpret_cast<Bytef*>(out.data()), &destLen,
                 reinterpret_cast<const Bytef*>(plain.constData()),
                 static_cast<uLong>(plain.size())) != Z_OK) {
        return QByteArray();
    }
    out.resize(static_cast<int>(destLen));
    return out;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir temp;
    if (!require(temp.isValid(), "temporary dir should be valid")) {
        return 1;
    }

    // 1. Real DOCX extraction via self-written ZIP reader (no Qt private QZipReader!)
    {
        const QString docxPath = temp.filePath(QStringLiteral("sample.docx"));
        const QByteArray wordXml = QByteArray(
            "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
            "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
            "<w:body>"
            "<w:p><w:r><w:t>项目标题：对比大师</w:t></w:r>"
            "<w:del><w:r><w:delText>已删除文本</w:delText></w:r></w:del></w:p>"
            "<w:tbl><w:tr>"
            "<w:tc><w:p><w:r><w:t>列A</w:t></w:r></w:p></w:tc>"
            "<w:tc><w:p><w:r><w:t>列B</w:t></w:r></w:p></w:tc>"
            "</w:tr></w:tbl>"
            "</w:body></w:document>");
        const QByteArray footnotesXml = QByteArray(
            "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
            "<w:footnotes xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
            "<w:footnote w:type=\"separator\" w:id=\"0\"><w:p><w:r><w:t>---</w:t></w:r></w:p></w:footnote>"
            "<w:footnote w:id=\"1\"><w:p><w:r><w:t>脚注说明</w:t></w:r></w:p></w:footnote>"
            "</w:footnotes>");
        const QByteArray header1Xml = QByteArray(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<w:hdr xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
            "<w:p><w:r><w:t>页眉第一段</w:t></w:r></w:p></w:hdr>");
        const QByteArray header2Xml = QByteArray(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<w:hdr xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
            "<w:p><w:r><w:t>页眉第二段</w:t></w:r></w:p></w:hdr>");
        const QByteArray footer1Xml = QByteArray(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<w:ftr xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
            "<w:p><w:r><w:t>页脚机密标识</w:t></w:r></w:p></w:ftr>");
        const QByteArray endnotesXml = QByteArray(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<w:endnotes xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
            "<w:endnote w:id=\"1\"><w:p><w:r><w:t>尾注参考文献</w:t></w:r></w:p></w:endnote>"
            "</w:endnotes>");
        const QByteArray commentsXml = QByteArray(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<w:comments xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
            "<w:comment w:id=\"0\" w:author=\"评审员A\"><w:p><w:r><w:t>请核对数据口径</w:t></w:r></w:p></w:comment>"
            "</w:comments>");

        auto makePut = [](const QString& entryPath, const QByteArray& payload) {
            archivewriter::WriteOperation op;
            op.kind = archivewriter::WriteOperation::PutBytes;
            op.entryPath = entryPath;
            op.payload = payload;
            return op;
        };

        QString err;
        require(archivewriter::modifyArchive(
                    docxPath,
                    {makePut(QStringLiteral("word/document.xml"), wordXml),
                     makePut(QStringLiteral("word/header2.xml"), header2Xml),
                     makePut(QStringLiteral("word/header1.xml"), header1Xml),
                     makePut(QStringLiteral("word/footer1.xml"), footer1Xml),
                     makePut(QStringLiteral("word/footnotes.xml"), footnotesXml),
                     makePut(QStringLiteral("word/endnotes.xml"), endnotesXml),
                     makePut(QStringLiteral("word/comments.xml"), commentsXml)},
                    &err),
                "build enhanced DOCX archive with headers/footers/footnotes/endnotes/comments");

        QString extracted;
        require(textcompare::docext::extractDocxText(docxPath, &extracted, &err),
                "extractDocxText should succeed using self-written ZIP reader");
        const int idxHdr1 = extracted.indexOf(QString::fromUtf8("页眉第一段"));
        const int idxHdr2 = extracted.indexOf(QString::fromUtf8("页眉第二段"));
        const int idxBody = extracted.indexOf(QString::fromUtf8("项目标题：对比大师"));
        const int idxFtr = extracted.indexOf(QString::fromUtf8("页脚机密标识"));
        const int idxFn = extracted.indexOf(QString::fromUtf8("脚注说明"));
        const int idxEn = extracted.indexOf(QString::fromUtf8("尾注参考文献"));
        const int idxCmt = extracted.indexOf(QString::fromUtf8("评审员A: 请核对数据口径"));
        require(idxHdr1 >= 0 && idxHdr2 > idxHdr1 && idxBody > idxHdr2
                    && idxFtr > idxBody && idxFn > idxFtr && idxEn > idxFn && idxCmt > idxEn
                    && extracted.contains(QString::fromUtf8("列A | 列B"))
                    && !extracted.contains(QString::fromUtf8("已删除文本"))
                    && !extracted.contains(QStringLiteral("---")),
                "extractDocxText must extract headers (numeric order), body, tables, footers, footnotes, endnotes, comments and skip w:del/separator");

        // Malformed DOCX variants
        const QString zeroDocx = temp.filePath(QStringLiteral("zero.docx"));
        const QString garbageDocx = temp.filePath(QStringLiteral("garbage.docx"));
        const QString missingXmlDocx = temp.filePath(QStringLiteral("no_doc_xml.docx"));
        const QString badXmlDocx = temp.filePath(QStringLiteral("bad_xml.docx"));
        require(writeRawFile(zeroDocx, QByteArray())
                    && writeRawFile(garbageDocx, QByteArray("not a zip at all")),
                "write malformed DOCX files");

        archivewriter::WriteOperation opDummy;
        opDummy.kind = archivewriter::WriteOperation::PutBytes;
        opDummy.entryPath = QStringLiteral("other/hello.txt");
        opDummy.payload = QByteArray("hi");
        require(archivewriter::modifyArchive(missingXmlDocx, {opDummy}, &err),
                "build DOCX missing word/document.xml");

        archivewriter::WriteOperation opBadXml;
        opBadXml.kind = archivewriter::WriteOperation::PutBytes;
        opBadXml.entryPath = QStringLiteral("word/document.xml");
        opBadXml.payload = QByteArray("<w:document><unclosed>");
        require(archivewriter::modifyArchive(badXmlDocx, {opBadXml}, &err),
                "build DOCX with malformed XML");

        require(!textcompare::docext::extractDocxText(zeroDocx, &extracted, &err), "0-byte docx must fail");
        require(!textcompare::docext::extractDocxText(garbageDocx, &extracted, &err), "garbage docx must fail");
        require(!textcompare::docext::extractDocxText(missingXmlDocx, &extracted, &err), "docx missing document.xml must fail");
        require(!textcompare::docext::extractDocxText(badXmlDocx, &extracted, &err), "docx with broken XML must fail");
    }

    // 2. Minimal PDF extraction (FlateDecode), encrypted rejection, and corrupt PDF edge cases
    {
        const QString pdfPath = temp.filePath(QStringLiteral("sample.pdf"));
        const QByteArray streamPlain("BT /F1 12 Tf 72 720 Td (Hello Compare PDF 2026) Tj ET");
        const QByteArray streamZip = zlibCompress(streamPlain);
        require(!streamZip.isEmpty(), "compress PDF stream with zlib");

        QByteArray pdf = "%PDF-1.4\n"
                         "1 0 obj << /Type /Catalog /Pages 2 0 R >> endobj\n"
                         "2 0 obj << /Type /Pages /Kids [3 0 R] /Count 1 >> endobj\n"
                         "3 0 obj << /Type /Page /Parent 2 0 R /Contents 4 0 R >> endobj\n"
                         "4 0 obj << /Filter /FlateDecode /Length ";
        pdf += QByteArray::number(streamZip.size());
        pdf += " >>\nstream\n";
        pdf += streamZip;
        pdf += "\nendstream\nendobj\n%%EOF\n";
        require(writeRawFile(pdfPath, pdf), "write minimal valid PDF fixture");

        QString extracted, err;
        require(textcompare::docext::extractPdfText(pdfPath, &extracted, &err)
                    && extracted.contains(QStringLiteral("Hello Compare PDF 2026")),
                "extractPdfText must inflate FlateDecode stream and extract literal text");

        const QString zeroPdf = temp.filePath(QStringLiteral("zero.pdf"));
        const QString badPdf = temp.filePath(QStringLiteral("bad.pdf"));
        const QString encPdf = temp.filePath(QStringLiteral("encrypted.pdf"));
        require(writeRawFile(zeroPdf, QByteArray())
                    && writeRawFile(badPdf, QByteArray("INVALID HEADER"))
                    && writeRawFile(encPdf, QByteArray("%PDF-1.4\ntrailer << /Encrypt 10 0 R >>\n%%EOF\n")),
                "write malformed/encrypted PDF fixtures");

        require(!textcompare::docext::extractPdfText(zeroPdf, &extracted, &err), "0-byte PDF must fail");
        require(!textcompare::docext::extractPdfText(badPdf, &extracted, &err), "invalid PDF header must fail");
        require(!textcompare::docext::extractPdfText(encPdf, &extracted, &err)
                    && err.contains(QString::fromUtf8("加密")),
                "encrypted PDF must be rejected with Chinese encryption message");
    }

    // 3. PPTX extraction: numerical slide ordering (1, 2, 10), tables, rels-bound notesSlide, and malformed guards
    {
        auto makePut = [](const QString& entryPath, const QByteArray& payload) {
            archivewriter::WriteOperation op;
            op.kind = archivewriter::WriteOperation::PutBytes;
            op.entryPath = entryPath;
            op.payload = payload;
            return op;
        };
        const QString pptxPath = temp.filePath(QStringLiteral("deck.pptx"));
        const QByteArray slide1Xml(
            "<p:sld xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\""
            " xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\">"
            "<p:cSld><p:spTree><p:sp><p:txBody><a:p><a:r><a:t>第一页封面标题</a:t></a:r></a:p></p:txBody></p:sp>"
            "</p:spTree></p:cSld></p:sld>");
        const QByteArray slide2Xml(
            "<p:sld xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\""
            " xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\">"
            "<p:cSld><p:spTree><p:sp><p:txBody><a:p><a:r><a:t>第二页指标表格</a:t></a:r></a:p></p:txBody></p:sp>"
            "<a:tbl><a:tr><a:tc><a:txBody><a:p><a:r><a:t>指标</a:t></a:r></a:p></a:txBody></a:tc>"
            "<a:tc><a:txBody><a:p><a:r><a:t>数值</a:t></a:r></a:p></a:txBody></a:tc></a:tr></a:tbl>"
            "</p:spTree></p:cSld></p:sld>");
        const QByteArray slide10Xml(
            "<p:sld xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\""
            " xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\">"
            "<p:cSld><p:spTree><p:sp><p:txBody><a:p><a:r><a:t>第十页总结致谢</a:t></a:r></a:p></p:txBody></p:sp>"
            "</p:spTree></p:cSld></p:sld>");
        const QByteArray slide1Rels(
            "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
            "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/slideLayout\" Target=\"../slideLayouts/slideLayout1.xml\"/>"
            "</Relationships>");
        const QByteArray slide2Rels(
            "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
            "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/notesSlide\" Target=\"../notesSlides/notesSlide9.xml\"/>"
            "</Relationships>");
        const QByteArray notes9Xml(
            "<p:notes xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\""
            " xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\">"
            "<p:cSld><p:spTree>"
            "<p:sp><p:nvSpPr><p:nvPr><p:ph type=\"sldNum\"/></p:nvPr></p:nvSpPr><p:txBody><a:p><a:r><a:t>99</a:t></a:r></a:p></p:txBody></p:sp>"
            "<p:sp><p:nvSpPr><p:nvPr><p:ph type=\"body\"/></p:nvPr></p:nvSpPr><p:txBody><a:p><a:r><a:t>演讲者备注：强调性能翻倍</a:t></a:r></a:p></p:txBody></p:sp>"
            "</p:spTree></p:cSld></p:notes>");
        const QByteArray strayNotes1Xml(
            "<p:notes xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\""
            " xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\">"
            "<p:cSld><p:spTree><p:sp><p:txBody><a:p><a:r><a:t>未关联备注</a:t></a:r></a:p></p:txBody></p:sp></p:spTree></p:cSld></p:notes>");

        QString err;
        // Write slides deliberately in non-numeric order: slide10, slide2, slide1
        require(archivewriter::modifyArchive(
                    pptxPath,
                    {makePut(QStringLiteral("ppt/slides/slide10.xml"), slide10Xml),
                     makePut(QStringLiteral("ppt/slides/slide2.xml"), slide2Xml),
                     makePut(QStringLiteral("ppt/slides/slide1.xml"), slide1Xml),
                     makePut(QStringLiteral("ppt/slides/_rels/slide1.xml.rels"), slide1Rels),
                     makePut(QStringLiteral("ppt/slides/_rels/slide2.xml.rels"), slide2Rels),
                     makePut(QStringLiteral("ppt/notesSlides/notesSlide9.xml"), notes9Xml),
                     makePut(QStringLiteral("ppt/notesSlides/notesSlide1.xml"), strayNotes1Xml)},
                    &err),
                "build valid multi-slide PPTX archive");

        QString extracted;
        require(textcompare::isDocumentTextPath(pptxPath)
                    && textcompare::extractDocumentText(pptxPath, &extracted, &err),
                "extractDocumentText must support .pptx");
        const int p1 = extracted.indexOf(QString::fromUtf8("第一页封面标题"));
        const int p2 = extracted.indexOf(QString::fromUtf8("第二页指标表格"));
        const int pTbl = extracted.indexOf(QString::fromUtf8("指标 | 数值"));
        const int pNote = extracted.indexOf(QString::fromUtf8("演讲者备注：强调性能翻倍"));
        const int p10 = extracted.indexOf(QString::fromUtf8("第十页总结致谢"));
        require(p1 >= 0 && p2 > p1 && pTbl > p2 && pNote > pTbl && p10 > pNote
                    && !extracted.contains(QStringLiteral("99"))
                    && !extracted.contains(QString::fromUtf8("未关联备注")),
                "PPTX extraction must sort slides numerically (1 < 2 < 10), extract tables and rels-bound notes, and skip sldNum/unlinked notes");

        const QString badPptx = temp.filePath(QStringLiteral("bad.pptx"));
        const QString noSlidePptx = temp.filePath(QStringLiteral("noslide.pptx"));
        require(writeRawFile(badPptx, QByteArray("not a zip"))
                    && archivewriter::modifyArchive(noSlidePptx, {makePut(QStringLiteral("dummy.txt"), QByteArray("x"))}, &err),
                "write malformed PPTX fixtures");
        require(!textcompare::docext::extractPptxText(badPptx, &extracted, &err)
                    && !textcompare::docext::extractPptxText(noSlidePptx, &extracted, &err),
                "malformed PPTX files must fail cleanly");
    }

    // 4. ODT extraction: headings, paragraphs, spaces/tabs/breaks, lists, tables, and malformed guards
    {
        auto makePut = [](const QString& entryPath, const QByteArray& payload) {
            archivewriter::WriteOperation op;
            op.kind = archivewriter::WriteOperation::PutBytes;
            op.entryPath = entryPath;
            op.payload = payload;
            return op;
        };
        const QString odtPath = temp.filePath(QStringLiteral("doc.odt"));
        const QByteArray contentXml(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<office:document-content xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\""
            " xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\""
            " xmlns:table=\"urn:oasis:names:tc:opendocument:xmlns:table:1.0\">"
            "<office:automatic-styles><style:style xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\" style:name=\"S1\"/></office:automatic-styles>"
            "<office:body><office:text>"
            "<text:h text:outline-level=\"1\">第一章 架构设计</text:h>"
            "<text:p>支持多空格<text:s text:c=\"2\"/>与<text:tab/>制表符</text:p>"
            "<text:list><text:list-item><text:p>列表项甲</text:p></text:list-item>"
            "<text:list-item><text:p>列表项乙</text:p></text:list-item></text:list>"
            "<table:table><table:table-row>"
            "<table:table-cell><text:p>字段</text:p></table:table-cell>"
            "<table:table-cell><text:p>说明</text:p></table:table-cell>"
            "</table:table-row></table:table>"
            "</office:text></office:body></office:document-content>");
        QString err;
        require(archivewriter::modifyArchive(odtPath, {makePut(QStringLiteral("content.xml"), contentXml)}, &err),
                "build valid ODT archive");
        QString extracted;
        require(textcompare::isDocumentTextPath(odtPath)
                    && textcompare::extractDocumentText(odtPath, &extracted, &err)
                    && extracted.contains(QString::fromUtf8("第一章 架构设计"))
                    && extracted.contains(QString::fromUtf8("支持多空格  与\t制表符"))
                    && extracted.contains(QString::fromUtf8("- 列表项甲"))
                    && extracted.contains(QString::fromUtf8("- 列表项乙"))
                    && extracted.contains(QString::fromUtf8("字段 | 说明")),
                "ODT extraction must extract headings, paragraphs, spaces/tabs, lists, and tables");

        const QString badOdt = temp.filePath(QStringLiteral("bad.odt"));
        const QString brokenXmlOdt = temp.filePath(QStringLiteral("broken_xml.odt"));
        require(writeRawFile(badOdt, QByteArray("bad"))
                    && archivewriter::modifyArchive(brokenXmlOdt, {makePut(QStringLiteral("content.xml"), QByteArray("<office><broken>"))}, &err),
                "write malformed ODT fixtures");
        require(!textcompare::docext::extractOdtText(badOdt, &extracted, &err)
                    && !textcompare::docext::extractOdtText(brokenXmlOdt, &extracted, &err),
                "malformed ODT files must fail cleanly");
    }

    // 5. RTF extraction: GBK codepage + \'xx, \uN/\ucN + negative signed \u, tables, ignored destinations, \bin, deep-nesting DoS guard
    {
        const QString rtfPath = temp.filePath(QStringLiteral("sample.rtf"));
        // \'d6\'d0\'ce\'c4 = "中文" in GBK (cp936); \u27979? = "测", \u-27056? = U+9650 "限"
        const QByteArray rtfBytes(
            "{\\rtf1\\ansi\\ansicpg936\\deff0"
            "{\\fonttbl{\\f0\\fcharset134{\\*\\panose 02010600} SimSun;}}"
            "{\\colortbl;\\red0\\green0\\blue0;}"
            "{\\stylesheet{\\s0 Normal;}}"
            "{\\*\\generator HiddenGeneratorNoise}"
            "{\\pict 01020304AABBCCDD}"
            "\\bin4{{}}"
            "\\pard \\'d6\\'d0\\'ce\\'c4 \\uc1\\u27979?\\u-27056?\\uc2\\u20013\\'d6\\'d0\\par "
            "Col1\\tab Val1\\line "
            "CellA\\cell CellB\\cell\\row "
            "CellC\\cell CellD\\cell\\row"
            "}");
        require(writeRawFile(rtfPath, rtfBytes), "write valid Chinese/table RTF fixture");
        QString extracted, err;
        require(textcompare::isDocumentTextPath(rtfPath)
                    && textcompare::extractDocumentText(rtfPath, &extracted, &err)
                    && extracted.contains(QString::fromUtf8("中文 测限中"))
                    && extracted.contains(QStringLiteral("Col1\tVal1"))
                    && extracted.contains(QStringLiteral("CellA | CellB"))
                    && extracted.contains(QStringLiteral("CellC | CellD"))
                    && !extracted.contains(QStringLiteral("SimSun"))
                    && !extracted.contains(QStringLiteral("HiddenGeneratorNoise"))
                    && !extracted.contains(QStringLiteral("AABBCCDD")),
                "RTF extractor must decode GBK/\\uN/\\ucN, preserve tabs/tables, honor \\bin, and strip ignored groups");

        const QString badRtf = temp.filePath(QStringLiteral("bad.rtf"));
        const QString deepRtf = temp.filePath(QStringLiteral("deep.rtf"));
        const QString extraCloseRtf = temp.filePath(QStringLiteral("extra_close.rtf"));
        const QString unclosedRtf = temp.filePath(QStringLiteral("unclosed.rtf"));
        const QString utf8Rtf = temp.filePath(QStringLiteral("utf8.rtf"));
        QByteArray deepPayload("{\\rtf1 ");
        deepPayload.append(QByteArray(300, '{'));
        deepPayload.append("boom");
        deepPayload.append(QByteArray(300, '}'));
        deepPayload.append('}');
        require(writeRawFile(badRtf, QByteArray("not rtf"))
                    && writeRawFile(deepRtf, deepPayload)
                    && writeRawFile(extraCloseRtf, QByteArray("{\\rtf1 hi}}"))
                    && writeRawFile(unclosedRtf, QByteArray("{\\rtf1{\\fonttbl"))
                    && writeRawFile(utf8Rtf, QByteArray("{\\rtf1\\ansi\\ansicpg65001 \\'e4\\'b8\\'ad\\'e6\\'96\\'87}")),
                "write malformed and UTF-8 RTF fixtures");
        require(!textcompare::docext::extractRtfText(badRtf, &extracted, &err), "non-RTF header must fail");
        require(!textcompare::docext::extractRtfText(deepRtf, &extracted, &err)
                    && err.contains(QString::fromUtf8("嵌套深度")),
                "deeply nested RTF must be rejected with Chinese depth-limit error");
        require(!textcompare::docext::extractRtfText(unclosedRtf, &extracted, &err),
                "unclosed empty RTF must fail cleanly");
        require(textcompare::docext::extractRtfText(extraCloseRtf, &extracted, &err)
                    && extracted.trimmed() == QStringLiteral("hi"),
                "RTF with trailing extra closing brace after root must stop cleanly at root end");
        require(textcompare::docext::extractRtfText(utf8Rtf, &extracted, &err)
                    && extracted.contains(QString::fromUtf8("中文")),
                "UTF-8 codepage (\\ansicpg65001) RTF hex escapes must decode to Chinese");
    }

    // 6. Complex-layout PDF coordinate reflow: multi-column reading order, tabular \t alignment, flipped CTM + multi-stream /Contents, malformed resilience
    {
        auto buildPdfFromStreams = [](const QVector<QByteArray>& pageStreams, bool multiContentsArray) {
            QByteArray pdf = "%PDF-1.4\n"
                             "1 0 obj << /Type /Catalog /Pages 2 0 R >> endobj\n"
                             "2 0 obj << /Type /Pages /Kids [3 0 R] /Count 1 >> endobj\n";
            if (multiContentsArray) {
                pdf += "3 0 obj << /Type /Page /Parent 2 0 R /Contents [";
                for (int i = 0; i < pageStreams.size(); ++i) {
                    pdf += QByteArray::number(4 + i) + " 0 R ";
                }
                pdf += "] >> endobj\n";
            } else {
                pdf += "3 0 obj << /Type /Page /Parent 2 0 R /Contents 4 0 R >> endobj\n";
            }
            for (int i = 0; i < pageStreams.size(); ++i) {
                const QByteArray z = zlibCompress(pageStreams.at(i));
                pdf += QByteArray::number(4 + i) + " 0 obj << /Filter /FlateDecode /Length "
                    + QByteArray::number(z.size()) + " >>\nstream\n" + z + "\nendstream\nendobj\n";
            }
            pdf += "%%EOF\n";
            return pdf;
        };

        // 6A. Two-column article with full-width header/footer emitted in SCRAMBLED order + q/Q/cm transforms
        const QString twoColPdf = temp.filePath(QStringLiteral("twocol.pdf"));
        const QByteArray twoColStream(
            "q 1 0 0 1 320 0 cm "
            "BT /F1 12 Tf 1 0 0 1 0 688 Tm (Right column third paragraph line here) Tj ET "
            "Q "
            "BT /F1 12 Tf 1 0 0 1 72 720 Tm 16 TL "
            "(Left column first paragraph line here) Tj T* "
            "(Left column second paragraph line here) Tj ET "
            "BT /F1 12 Tf 1 0 0 1 320 720 Tm (Right column first paragraph line here) Tj "
            "0 -16 TD (Right column second paragraph line here) Tj ET "
            "BT /F1 12 Tf 1 0 0 1 72 48 Tm (Footer spanning across both left and right columns nicely) Tj ET "
            "BT /F1 14 Tf 1 0 0 1 72 760 Tm (Full Width Header Title Spanning Both Columns) Tj ET "
            "BT /F1 12 Tf 1 0 0 1 72 688 Tm (Left column third paragraph line here) Tj "
            "0 -16 Td (Left column fourth paragraph line here) Tj ET "
            "q 1 0 0 1 320 0 cm BT /F1 12 Tf 0 672 Td (Right column fourth paragraph line here) Tj ET Q");
        require(writeRawFile(twoColPdf, buildPdfFromStreams({twoColStream}, false)),
                "write two-column PDF fixture");
        QString extracted, err;
        require(textcompare::docext::extractPdfText(twoColPdf, &extracted, &err),
                "two-column PDF extraction must succeed");
        const int posHdr = extracted.indexOf(QStringLiteral("Full Width Header Title"));
        const int posL1 = extracted.indexOf(QStringLiteral("Left column first"));
        const int posL2 = extracted.indexOf(QStringLiteral("Left column second"));
        const int posL3 = extracted.indexOf(QStringLiteral("Left column third"));
        const int posL4 = extracted.indexOf(QStringLiteral("Left column fourth"));
        const int posR1 = extracted.indexOf(QStringLiteral("Right column first"));
        const int posR2 = extracted.indexOf(QStringLiteral("Right column second"));
        const int posR3 = extracted.indexOf(QStringLiteral("Right column third"));
        const int posR4 = extracted.indexOf(QStringLiteral("Right column fourth"));
        const int posFtr = extracted.indexOf(QStringLiteral("Footer spanning across"));
        require(posHdr >= 0 && posL1 > posHdr && posL2 > posL1 && posL3 > posL2 && posL4 > posL3
                    && posR1 > posL4 && posR2 > posR1 && posR3 > posR2 && posR4 > posR3
                    && posFtr > posR4,
                "two-column PDF coordinate reflow must order header -> left column top-to-bottom -> right column top-to-bottom -> footer");

        // 6B. Tabular report PDF must stay row-by-row with \t column separation (NOT split into prose columns)
        const QString tablePdf = temp.filePath(QStringLiteral("table.pdf"));
        const QByteArray tableStream(
            "BT /F1 12 Tf "
            "1 0 0 1 72 700 Tm (Item) Tj 1 0 0 1 280 700 Tm (Qty) Tj 1 0 0 1 420 700 Tm (Price) Tj "
            "1 0 0 1 420 684 Tm ($5.00) Tj 1 0 0 1 72 684 Tm (Apple) Tj 1 0 0 1 280 684 Tm (10) Tj "
            "1 0 0 1 72 668 Tm [(Orange) -3000 (30) -3000 ($9.50)] TJ "
            "ET");
        require(writeRawFile(tablePdf, buildPdfFromStreams({tableStream}, false)),
                "write tabular PDF fixture");
        require(textcompare::docext::extractPdfText(tablePdf, &extracted, &err)
                    && extracted.contains(QStringLiteral("Item\tQty\tPrice"))
                    && extracted.contains(QStringLiteral("Apple\t10\t$5.00"))
                    && extracted.contains(QStringLiteral("Orange\t30\t$9.50")),
                "tabular PDF coordinate reflow must preserve row order and emit tab-separated columns");

        // 6C. Flipped CTM (1 0 0 -1 0 792 cm) + multi-stream /Contents [4 0 R 5 0 R]
        const QString flippedPdf = temp.filePath(QStringLiteral("flipped.pdf"));
        const QByteArray part1("q 1 0 0 -1 0 792 cm BT /F1 12 Tf 1 0 0 -1 72 100 Tm (Top Flipped Line) Tj ET Q");
        const QByteArray part2("q 1 0 0 -1 0 792 cm BT /F1 12 Tf 1 0 0 -1 72 140 Tm (Bottom Flipped Line) Tj ET Q");
        require(writeRawFile(flippedPdf, buildPdfFromStreams({part2, part1}, true)),
                "write multi-stream flipped-CTM PDF fixture");
        require(textcompare::docext::extractPdfText(flippedPdf, &extracted, &err)
                    && extracted.indexOf(QStringLiteral("Top Flipped Line")) >= 0
                    && extracted.indexOf(QStringLiteral("Bottom Flipped Line"))
                        > extracted.indexOf(QStringLiteral("Top Flipped Line")),
                "multi-stream /Contents + flipped CTM PDF must reflow top-to-bottom cleanly");

        // 6D. Chinese ToUnicode CMap + coordinate reflow integration
        const QString cjkPdf = temp.filePath(QStringLiteral("cjk_cmap.pdf"));
        const QByteArray cmapPlain(
            "/CIDInit /ProcSet findresource begin\n"
            "1 begincodespacerange\n<0001> <0004>\nendcodespacerange\n"
            "4 beginbfchar\n"
            "<0001> <5BF9>\n<0002> <6BD4>\n<0003> <5927>\n<0004> <5E08>\n"
            "endbfchar\nendcmap\n");
        const QByteArray cjkStreamPlain(
            "BT /F1 12 Tf 1 0 0 1 72 680 Tm <00030004> Tj "
            "1 0 0 1 72 720 Tm <00010002> Tj ET");
        const QByteArray cmapZip = zlibCompress(cmapPlain);
        const QByteArray cjkZip = zlibCompress(cjkStreamPlain);
        QByteArray cjkPdfBytes = "%PDF-1.5\n"
            "1 0 obj << /Type /Catalog /Pages 2 0 R >> endobj\n"
            "2 0 obj << /Type /Pages /Kids [3 0 R] /Count 1 >> endobj\n"
            "3 0 obj << /Type /Page /Parent 2 0 R /Resources << /Font << /F1 5 0 R >> >> /Contents 6 0 R >> endobj\n"
            "4 0 obj << /Filter /FlateDecode /Length " + QByteArray::number(cmapZip.size())
            + " >>\nstream\n" + cmapZip + "\nendstream\nendobj\n"
            "5 0 obj << /Type /Font /Subtype /Type0 /ToUnicode 4 0 R >> endobj\n"
            "6 0 obj << /Filter /FlateDecode /Length " + QByteArray::number(cjkZip.size())
            + " >>\nstream\n" + cjkZip + "\nendstream\nendobj\n%%EOF\n";
        require(writeRawFile(cjkPdf, cjkPdfBytes), "write Chinese ToUnicode CMap PDF fixture");
        require(textcompare::docext::extractPdfText(cjkPdf, &extracted, &err)
                    && extracted.indexOf(QString::fromUtf8("对比")) >= 0
                    && extracted.indexOf(QString::fromUtf8("大师"))
                        > extracted.indexOf(QString::fromUtf8("对比")),
                "Chinese ToUnicode CMap PDF must decode CJK glyphs and reflow top-to-bottom by Y coordinate");

        // 6E. Malformed PDF stress: excessive q nesting, extreme coordinates, unclosed literal string
        const QString stressPdf = temp.filePath(QStringLiteral("stress.pdf"));
        QByteArray stressStream;
        for (int k = 0; k < 150; ++k) stressStream.append("q ");
        stressStream.append("1e308 0 0 1e308 1e308 1e308 cm BT /F1 12 Tf 72 700 Td (SafeText) Tj (unclosed");
        require(writeRawFile(stressPdf, buildPdfFromStreams({stressStream}, false)),
                "write malformed coordinate stress PDF");
        require(textcompare::docext::extractPdfText(stressPdf, &extracted, &err)
                    && extracted.contains(QStringLiteral("SafeText")),
                "malformed PDF with deep q stack, huge cm, and unclosed string must not crash or overflow");

        // 6F. Inline image (BI ... ID ... EI) containing unbalanced '(' and '<' in ASCII85 data
        //     must NOT swallow subsequent BT ... ET text blocks (real-world pdfminer issue-1008 regression)
        const QString inlineImgPdf = temp.filePath(QStringLiteral("inline_img.pdf"));
        const QByteArray inlineImgStream(
            "q\r\n"
            "BI\r\n  /W 4 /H 4 /BPC 8 /CS /RGB /F [/A85 /Fl]\r\n"
            "ID\r\nGb\"/l4(unbalanced<hex(data_with_BT_inside~>\r\nEI\r\n"
            "Q\r\n"
            "BT /F1 12 Tf 1 0 0 1 72 700 Tm (Recovered After Inline Image) Tj ET\r\n");
        require(writeRawFile(inlineImgPdf, buildPdfFromStreams({inlineImgStream}, false)),
                "write inline-image PDF fixture");
        require(textcompare::docext::extractPdfText(inlineImgPdf, &extracted, &err)
                    && extracted.contains(QStringLiteral("Recovered After Inline Image")),
                "PDF text after BI/ID/EI inline image with unbalanced '(' must be extracted");
    }

    // 7. v8.0.1 security: bounded cumulative total bytes cap across multi-entry ZIP (zero 8x batch amplification)
    {
        const QString multiZip = temp.filePath(QStringLiteral("multi_budget.zip"));
        const QByteArray payload(128 * 1024, 'A');
        QVector<archivewriter::WriteOperation> ops;
        QStringList names;
        for (int i = 0; i < 6; ++i) {
            const QString name = QStringLiteral("part_%1.xml").arg(i);
            names.append(name);
            archivewriter::WriteOperation op;
            op.kind = archivewriter::WriteOperation::PutBytes;
            op.entryPath = name;
            op.payload = payload;
            ops.append(op);
        }
        QString wErr;
        require(archivewriter::modifyArchive(multiZip, ops, &wErr),
                "write multi-entry zip fixture for total budget check");

        QHash<QString, archivecompare::BoundedZipReadItem> readItems;
        QString rErr;
        // 6 * 128 KiB = 768 KiB total; cap at 256 KiB per entry and 300 KiB total MUST abort immediately
        require(!archivecompare::readBoundedZipEntries(
                    multiZip, names, 256ull * 1024ull, &readItems, &rErr, 300ull * 1024ull)
                    && readItems.isEmpty()
                    && rErr.contains(QStringLiteral("安全上限")),
                "readBoundedZipEntries must enforce cumulative maxTotalBytes in streaming loop");
    }

    if (g_failures > 0) {
        std::cerr << "test_document_extractor finished with " << g_failures << " failure(s)." << std::endl;
        return 1;
    }
    return 0;
}
