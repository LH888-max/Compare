#include "archivewriter.h"
#include "document_extractor.h"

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
            "<w:footnote w:id=\"1\"><w:p><w:r><w:t>脚注说明</w:t></w:r></w:p></w:footnote>"
            "</w:footnotes>");

        archivewriter::WriteOperation opDoc;
        opDoc.kind = archivewriter::WriteOperation::PutBytes;
        opDoc.entryPath = QStringLiteral("word/document.xml");
        opDoc.payload = wordXml;

        archivewriter::WriteOperation opFn;
        opFn.kind = archivewriter::WriteOperation::PutBytes;
        opFn.entryPath = QStringLiteral("word/footnotes.xml");
        opFn.payload = footnotesXml;

        QString err;
        require(archivewriter::modifyArchive(docxPath, {opDoc, opFn}, &err),
                "build minimal valid DOCX archive");

        QString extracted;
        require(textcompare::docext::extractDocxText(docxPath, &extracted, &err),
                "extractDocxText should succeed using self-written ZIP reader");
        require(extracted.contains(QString::fromUtf8("项目标题：对比大师"))
                    && extracted.contains(QString::fromUtf8("列A | 列B"))
                    && extracted.contains(QString::fromUtf8("脚注说明"))
                    && !extracted.contains(QString::fromUtf8("已删除文本")),
                "extractDocxText must extract Chinese paragraphs, tables, footnotes and skip w:del");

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

    if (g_failures > 0) {
        std::cerr << "test_document_extractor finished with " << g_failures << " failure(s)." << std::endl;
        return 1;
    }
    return 0;
}
